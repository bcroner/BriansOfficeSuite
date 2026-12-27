#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class FinancialFormulaEngine {
public:
    using SheetResolver = std::function<const ColumnStore*(std::string_view sheet_name)>;

    struct CellCoord {
        uint32_t col{0};
        size_t row{0};
    };

    struct QualifiedRange {
        std::string sheet_name;
        CellCoord start;
        CellCoord end;
    };

    [[nodiscard]] static std::optional<double> try_evaluate(std::string_view expr,
                                                            const ColumnStore& default_store,
                                                            const SheetResolver& resolver = nullptr) {
        expr = trim(expr);
        if (!expr.empty() && expr.front() == '=') expr.remove_prefix(1);
        expr = trim(expr);

        const size_t open_p = expr.find('(');
        if (open_p == std::string_view::npos || expr.back() != ')') return std::nullopt;

        const std::string fn = to_upper(trim(expr.substr(0, open_p)));
        const std::string_view inner = expr.substr(open_p + 1, expr.size() - open_p - 2);
        const auto args = split_args(inner);

        if (fn == "NPV" && args.size() >= 2) {
            const auto rate_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto flows = collect_numbers(args, 1, args.size(), default_store, resolver);
            if (!rate_opt.has_value() || flows.empty() || std::abs(1.0 + *rate_opt) < 1e-12) return std::nullopt;

            double npv = 0.0;
            const double base = 1.0 + *rate_opt;
            double denom = base;
            for (double cf : flows) {
                npv += cf / denom;
                denom *= base;
            }
            return npv;
        }

        if (fn == "IRR" && (args.size() == 1 || args.size() == 2)) {
            const auto flows = collect_numbers(args, 0, 1, default_store, resolver);
            if (flows.size() < 2) return std::nullopt;
            bool has_pos = false, has_neg = false;
            for (double cf : flows) {
                if (cf > 0.0) has_pos = true;
                if (cf < 0.0) has_neg = true;
            }
            if (!has_pos || !has_neg) return std::nullopt;

            double r = (args.size() == 2)
                ? resolve_scalar_number(args[1], default_store, resolver).value_or(0.1)
                : 0.1;
            if (r <= -0.9999) r = 0.1;

            for (int iter = 0; iter < 120; ++iter) {
                double f = 0.0;
                double df = 0.0;
                const double base = 1.0 + r;
                if (base <= 1e-9) {
                    r = 0.05;
                    continue;
                }
                double pow_t = 1.0;
                for (size_t t = 0; t < flows.size(); ++t) {
                    f += flows[t] / pow_t;
                    if (t >= 1) {
                        df -= (static_cast<double>(t) * flows[t]) / (pow_t * base);
                    }
                    pow_t *= base;
                }
                if (std::abs(f) < 1e-11) return r;
                if (std::abs(df) < 1e-14) break;
                double step = f / df;
                step = std::clamp(step, -0.5, 0.5);
                r -= step;
                if (r <= -0.9999) r = -0.95;
            }
            return r;
        }
        if ((fn == "PMT" || fn == "FV" || fn == "PV") && (args.size() >= 3 && args.size() <= 5)) {
            const auto rate_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto nper_opt = resolve_scalar_number(args[1], default_store, resolver);
            const auto v3_opt   = resolve_scalar_number(args[2], default_store, resolver);
            if (!rate_opt.has_value() || !nper_opt.has_value() || !v3_opt.has_value()) return std::nullopt;

            const double rate = *rate_opt;
            const double nper = *nper_opt;
            const double v4 = (args.size() >= 4) ? resolve_scalar_number(args[3], default_store, resolver).value_or(0.0) : 0.0;
            const double type = (args.size() == 5 && std::abs(resolve_scalar_number(args[4], default_store, resolver).value_or(0.0)) >= 1e-9) ? 1.0 : 0.0;

            if (fn == "PMT") {
                const double pv = *v3_opt;
                const double fv = v4;
                if (std::abs(nper) < 1e-12) return std::nullopt;
                if (std::abs(rate) < 1e-12) return -(pv + fv) / nper;
                const double pvif = std::pow(1.0 + rate, nper);
                return -(pv * pvif + fv) * rate / ((1.0 + rate * type) * (pvif - 1.0));
            }

            if (fn == "FV") {
                const double pmt = *v3_opt;
                const double pv = v4;
                if (std::abs(rate) < 1e-12) return -(pv + pmt * nper);
                const double pvif = std::pow(1.0 + rate, nper);
                return -(pv * pvif + pmt * (1.0 + rate * type) * (pvif - 1.0) / rate);
            }

            if (fn == "PV") {
                const double pmt = *v3_opt;
                const double fv = v4;
                if (std::abs(rate) < 1e-12) return -(fv + pmt * nper);
                const double pvif = std::pow(1.0 + rate, nper);
                return -(fv + pmt * (1.0 + rate * type) * (pvif - 1.0) / rate) / pvif;
            }
        }

        if (fn == "NPER" && (args.size() >= 3 && args.size() <= 5)) {
            const auto rate_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto pmt_opt  = resolve_scalar_number(args[1], default_store, resolver);
            const auto pv_opt   = resolve_scalar_number(args[2], default_store, resolver);
            if (!rate_opt.has_value() || !pmt_opt.has_value() || !pv_opt.has_value()) return std::nullopt;

            const double rate = *rate_opt;
            const double pmt  = *pmt_opt;
            const double pv   = *pv_opt;
            const double fv   = (args.size() >= 4) ? resolve_scalar_number(args[3], default_store, resolver).value_or(0.0) : 0.0;
            const double type = (args.size() == 5 && std::abs(resolve_scalar_number(args[4], default_store, resolver).value_or(0.0)) >= 1e-9) ? 1.0 : 0.0;

            if (std::abs(rate) < 1e-12) {
                if (std::abs(pmt) < 1e-12) return std::nullopt;
                return -(pv + fv) / pmt;
            }
            const double pmt_adj = pmt * (1.0 + rate * type);
            const double num = pmt_adj - fv * rate;
            const double den = pv * rate + pmt_adj;
            if (std::abs(den) < 1e-15 || (num / den) <= 0.0) return std::nullopt;
            return std::log(num / den) / std::log(1.0 + rate);
        }

        if (fn == "RATE" && (args.size() >= 3 && args.size() <= 6)) {
            const auto nper_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto pmt_opt  = resolve_scalar_number(args[1], default_store, resolver);
            const auto pv_opt   = resolve_scalar_number(args[2], default_store, resolver);
            if (!nper_opt.has_value() || !pmt_opt.has_value() || !pv_opt.has_value()) return std::nullopt;

            const double nper = *nper_opt;
            const double pmt  = *pmt_opt;
            const double pv   = *pv_opt;
            const double fv   = (args.size() >= 4) ? resolve_scalar_number(args[3], default_store, resolver).value_or(0.0) : 0.0;
            const double type = (args.size() >= 5 && std::abs(resolve_scalar_number(args[4], default_store, resolver).value_or(0.0)) >= 1e-9) ? 1.0 : 0.0;
            double r = (args.size() == 6) ? resolve_scalar_number(args[5], default_store, resolver).value_or(0.1) : 0.1;
            if (nper <= 0.0) return std::nullopt;
            if (r <= -0.9999) r = 0.05;

            for (int iter = 0; iter < 150; ++iter) {
                if (std::abs(r) < 1e-10) {
                    const double f0 = pv + pmt * nper + fv;
                    if (std::abs(f0) < 1e-10) return 0.0;
                    r = 1e-5;
                }
                const double pvif = std::pow(1.0 + r, nper);
                const double dpvif = nper * std::pow(1.0 + r, nper - 1.0);
                const double term = (1.0 + r * type) * (pvif - 1.0) / r;
                const double dterm = (type * (pvif - 1.0) + (1.0 + r * type) * dpvif) / r
                                   - (1.0 + r * type) * (pvif - 1.0) / (r * r);
                const double f = pv * pvif + pmt * term + fv;
                const double df = pv * dpvif + pmt * dterm;
                if (std::abs(f) < 1e-10) return r;
                if (std::abs(df) < 1e-14) break;
                double step = std::clamp(f / df, -0.25, 0.25);
                r -= step;
                if (r <= -0.9999) r = -0.95;
            }
            return r;
        }

        return std::nullopt;
    }

private:
    [[nodiscard]] static std::vector<double> collect_numbers(const std::vector<std::string_view>& args,
                                                             size_t begin_idx,
                                                             size_t end_idx,
                                                             const ColumnStore& default_store,
                                                             const SheetResolver& resolver) {
        std::vector<double> out;
        for (size_t i = begin_idx; i < end_idx && i < args.size(); ++i) {
            std::string_view tok = trim(args[i]);
            if (const auto rng = parse_qualified_range(tok); rng.has_value()) {
                const ColumnStore* st = resolve_store(rng->sheet_name, default_store, resolver);
                if (st == nullptr) continue;
                for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
                    for (uint32_t c = rng->start.col; c <= rng->end.col; ++c) {
                        const auto cell = st->get_cell(c, r);
                        if (std::holds_alternative<double>(cell)) {
                            out.push_back(std::get<double>(cell));
                        }
                    }
                }
            } else if (const auto num = resolve_scalar_number(tok, default_store, resolver); num.has_value()) {
                out.push_back(*num);
            }
        }
        return out;
    }

    [[nodiscard]] static std::optional<double> resolve_scalar_number(std::string_view token,
                                                                     const ColumnStore& default_store,
                                                                     const SheetResolver& resolver) {
        token = trim(token);
        std::string_view sheet_part;
        std::string_view coord_part = token;
        if (const size_t bang = token.find('!'); bang != std::string_view::npos) {
            sheet_part = trim_quotes(trim(token.substr(0, bang)));
            coord_part = trim(token.substr(bang + 1));
        }

        if (const auto coord = parse_coord(coord_part); coord.has_value()) {
            const ColumnStore* st = resolve_store(sheet_part, default_store, resolver);
            if (st == nullptr) return std::nullopt;
            const auto cell = st->get_cell(coord->col, coord->row);
            if (std::holds_alternative<double>(cell)) return std::get<double>(cell);
            return std::nullopt;
        }

        char* endp = nullptr;
        const std::string s(token);
        const double v = std::strtod(s.c_str(), &endp);
        if (endp != s.c_str() && *endp == '\0') return v;
        return std::nullopt;
    }

    [[nodiscard]] static const ColumnStore* resolve_store(std::string_view sheet_name,
                                                          const ColumnStore& default_store,
                                                          const SheetResolver& resolver) {
        if (sheet_name.empty()) return &default_store;
        if (resolver) {
            if (const ColumnStore* s = resolver(sheet_name); s != nullptr) return s;
        }
        return nullptr;
    }

    [[nodiscard]] static std::optional<QualifiedRange> parse_qualified_range(std::string_view sv) {
        sv = trim(sv);
        std::string sheet_name;
        if (const size_t bang = sv.find('!'); bang != std::string_view::npos) {
            sheet_name = std::string(trim_quotes(trim(sv.substr(0, bang))));
            sv = trim(sv.substr(bang + 1));
        }
        const size_t colon = sv.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        const auto a = parse_coord(sv.substr(0, colon));
        const auto b = parse_coord(sv.substr(colon + 1));
        if (!a.has_value() || !b.has_value()) return std::nullopt;
        return QualifiedRange{
            std::move(sheet_name),
            {std::min(a->col, b->col), std::min(a->row, b->row)},
            {std::max(a->col, b->col), std::max(a->row, b->row)}
        };
    }

    [[nodiscard]] static std::optional<CellCoord> parse_coord(std::string_view sv) {
        sv = trim(sv);
        size_t i = 0;
        uint32_t col = 0;
        while (i < sv.size() && std::isalpha(static_cast<unsigned char>(sv[i]))) {
            col = col * 26U + static_cast<uint32_t>(std::toupper(static_cast<unsigned char>(sv[i])) - 'A' + 1);
            ++i;
        }
        if (col == 0 || i == sv.size()) return std::nullopt;
        size_t row = 0;
        while (i < sv.size() && std::isdigit(static_cast<unsigned char>(sv[i]))) {
            row = row * 10 + static_cast<size_t>(sv[i] - '0');
            ++i;
        }
        if (row == 0 || i != sv.size()) return std::nullopt;
        return CellCoord{col - 1U, row - 1};
    }

    [[nodiscard]] static std::vector<std::string_view> split_args(std::string_view sv) {
        std::vector<std::string_view> out;
        int depth = 0;
        size_t start = 0;
        for (size_t i = 0; i < sv.size(); ++i) {
            if (sv[i] == '(') ++depth;
            else if (sv[i] == ')') --depth;
            else if (sv[i] == ',' && depth == 0) {
                out.push_back(sv.substr(start, i - start));
                start = i + 1;
            }
        }
        out.push_back(sv.substr(start));
        return out;
    }

    [[nodiscard]] static std::string_view trim(std::string_view sv) noexcept {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    }

    [[nodiscard]] static std::string_view trim_quotes(std::string_view sv) noexcept {
        if (sv.size() >= 2 && ((sv.front() == '\'' && sv.back() == '\'') || (sv.front() == '"' && sv.back() == '"'))) {
            sv.remove_prefix(1);
            sv.remove_suffix(1);
        }
        return sv;
    }

    [[nodiscard]] static std::string to_upper(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        return out;
    }
};

} // namespace bos::sheets
