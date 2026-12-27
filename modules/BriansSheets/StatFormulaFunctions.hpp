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

class StatFormulaEngine {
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

    // Evaluates =MEDIAN(...), =PERCENTILE(...), =STDEV(...), =STDEV.S(...), or =STDEV.P(...)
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

        if (fn == "MEDIAN" && !args.empty()) {
            auto vals = collect_numbers(args, 0, args.size(), default_store, resolver);
            if (vals.empty()) return std::nullopt;
            std::sort(vals.begin(), vals.end());
            const size_t n = vals.size();
            if ((n % 2) == 1) return vals[n / 2];
            return 0.5 * (vals[n / 2 - 1] + vals[n / 2]);
        }

        if ((fn == "PERCENTILE" || fn == "PERCENTILE.INC") && args.size() == 2) {
            auto vals = collect_numbers(args, 0, 1, default_store, resolver);
            const auto k_opt = resolve_scalar_number(args[1], default_store, resolver);
            if (vals.empty() || !k_opt.has_value() || *k_opt < 0.0 || *k_opt > 1.0) return std::nullopt;
            std::sort(vals.begin(), vals.end());
            if (vals.size() == 1) return vals[0];
            const double pos = (*k_opt) * static_cast<double>(vals.size() - 1);
            const size_t lo = static_cast<size_t>(std::floor(pos));
            const size_t hi = static_cast<size_t>(std::ceil(pos));
            const double frac = pos - static_cast<double>(lo);
            return vals[lo] + frac * (vals[hi] - vals[lo]);
        }

        if ((fn == "STDEV" || fn == "STDEV.S" || fn == "STDEV.P") && !args.empty()) {
            const auto vals = collect_numbers(args, 0, args.size(), default_store, resolver);
            const bool is_pop = (fn == "STDEV.P");
            if (vals.size() < (is_pop ? 1U : 2U)) return std::nullopt;

            double sum = 0.0;
            for (double v : vals) sum += v;
            const double mean = sum / static_cast<double>(vals.size());

            double sq_diff_sum = 0.0;
            for (double v : vals) {
                const double d = v - mean;
                sq_diff_sum += d * d;
            }
            const double denom = static_cast<double>(is_pop ? vals.size() : (vals.size() - 1));
            return std::sqrt(sq_diff_sum / denom);
        }

        if ((fn == "LARGE" || fn == "SMALL") && args.size() == 2) {
            auto vals = collect_numbers(args, 0, 1, default_store, resolver);
            const auto k_opt = resolve_scalar_number(args[1], default_store, resolver);
            if (vals.empty() || !k_opt.has_value()) return std::nullopt;
            const size_t k = static_cast<size_t>(std::trunc(*k_opt));
            if (k < 1 || k > vals.size()) return std::nullopt;

            if (fn == "LARGE") {
                std::sort(vals.begin(), vals.end(), std::greater<double>{});
            } else {
                std::sort(vals.begin(), vals.end(), std::less<double>{});
            }
            return vals[k - 1];
        }

        if ((fn == "RANK" || fn == "RANK.EQ") && (args.size() == 2 || args.size() == 3)) {
            const auto target_opt = resolve_scalar_number(args[0], default_store, resolver);
            auto vals = collect_numbers(args, 1, 2, default_store, resolver);
            if (!target_opt.has_value() || vals.empty()) return std::nullopt;

            const double order_val = (args.size() == 3)
                ? resolve_scalar_number(args[2], default_store, resolver).value_or(0.0)
                : 0.0;
            const bool ascending = (std::abs(order_val) >= 1e-9);

            if (ascending) {
                std::sort(vals.begin(), vals.end(), std::less<double>{});
            } else {
                std::sort(vals.begin(), vals.end(), std::greater<double>{});
            }

            for (size_t i = 0; i < vals.size(); ++i) {
                if (std::abs(vals[i] - *target_opt) < 1e-9) {
                    return static_cast<double>(i + 1);
                }
            }
            return std::nullopt;
        }

        if ((fn == "CORREL" || fn == "SLOPE" || fn == "INTERCEPT" || fn == "RSQ") && args.size() == 2) {
            const auto ys = collect_numbers(args, 0, 1, default_store, resolver);
            const auto xs = collect_numbers(args, 1, 2, default_store, resolver);
            if (ys.size() < 2 || ys.size() != xs.size()) return std::nullopt;

            double sum_x = 0.0, sum_y = 0.0;
            for (size_t i = 0; i < xs.size(); ++i) {
                sum_x += xs[i];
                sum_y += ys[i];
            }
            const double mean_x = sum_x / static_cast<double>(xs.size());
            const double mean_y = sum_y / static_cast<double>(ys.size());

            double s_xy = 0.0, s_xx = 0.0, s_yy = 0.0;
            for (size_t i = 0; i < xs.size(); ++i) {
                const double dx = xs[i] - mean_x;
                const double dy = ys[i] - mean_y;
                s_xy += dx * dy;
                s_xx += dx * dx;
                s_yy += dy * dy;
            }
            if (s_xx < 1e-15) return std::nullopt;
            const double slope = s_xy / s_xx;
            if (fn == "SLOPE") return slope;
            if (fn == "INTERCEPT") return mean_y - slope * mean_x;
            if (s_yy < 1e-15) return std::nullopt;
            const double r = s_xy / std::sqrt(s_xx * s_yy);
            if (fn == "RSQ") return r * r;
            return r;
        }

        if (fn == "COUNTBLANK" && args.size() == 1) {
            const auto rng = parse_qualified_range(trim(args[0]));
            if (!rng.has_value()) return std::nullopt;
            const ColumnStore* st = resolve_store(rng->sheet_name, default_store, resolver);
            if (st == nullptr) return std::nullopt;

            size_t blanks = 0;
            for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
                for (uint32_t c = rng->start.col; c <= rng->end.col; ++c) {
                    const auto cell = st->get_cell(c, r);
                    if (std::holds_alternative<std::monostate>(cell) ||
                        (std::holds_alternative<std::string>(cell) && std::get<std::string>(cell).empty())) {
                        ++blanks;
                    }
                }
            }
            return static_cast<double>(blanks);
        }

        if (fn == "COUNTA" && !args.empty()) {
            size_t non_empty = 0;
            for (std::string_view tok_raw : args) {
                std::string_view tok = trim(tok_raw);
                if (const auto rng = parse_qualified_range(tok); rng.has_value()) {
                    const ColumnStore* st = resolve_store(rng->sheet_name, default_store, resolver);
                    if (st == nullptr) continue;
                    for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
                        for (uint32_t c = rng->start.col; c <= rng->end.col; ++c) {
                            const auto cell = st->get_cell(c, r);
                            const bool is_blank = std::holds_alternative<std::monostate>(cell) ||
                                (std::holds_alternative<std::string>(cell) && std::get<std::string>(cell).empty());
                            if (!is_blank) ++non_empty;
                        }
                    }
                } else if (!tok.empty()) {
                    ++non_empty;
                }
            }
            return static_cast<double>(non_empty);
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
