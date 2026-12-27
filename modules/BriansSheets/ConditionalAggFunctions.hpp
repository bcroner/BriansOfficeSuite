#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class ConditionalAggEngine {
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

        const std::string fn_name = to_upper(trim(expr.substr(0, open_p)));
        const std::string_view inner = expr.substr(open_p + 1, expr.size() - open_p - 2);
        const auto args = split_args(inner);

        if (fn_name == "SUMIFS") return eval_target_agg(args, default_store, resolver, TargetAggOp::Sum);
        if (fn_name == "AVERAGEIFS") return eval_target_agg(args, default_store, resolver, TargetAggOp::Average);
        if (fn_name == "MAXIFS") return eval_target_agg(args, default_store, resolver, TargetAggOp::Max);
        if (fn_name == "MINIFS") return eval_target_agg(args, default_store, resolver, TargetAggOp::Min);
        if (fn_name == "COUNTIFS") return eval_countifs(args, default_store, resolver);
        return std::nullopt;
    }

private:
    struct CriteriaPair {
        const ColumnStore* store{nullptr};
        QualifiedRange range;
        std::string raw_criterion;
    };

    [[nodiscard]] static const ColumnStore* resolve_store(std::string_view sheet_name,
                                                          const ColumnStore& default_store,
                                                          const SheetResolver& resolver) {
        if (sheet_name.empty()) return &default_store;
        if (resolver) {
            if (const ColumnStore* s = resolver(sheet_name); s != nullptr) return s;
        }
        return nullptr;
    }

    enum class TargetAggOp : uint8_t { Sum, Average, Max, Min };

    [[nodiscard]] static std::optional<double> eval_target_agg(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver,
                                                               TargetAggOp op) {
        if (args.size() < 3 || ((args.size() - 1) % 2 != 0)) return std::nullopt;

        const auto target_rng = parse_qualified_range(args[0]);
        if (!target_rng.has_value()) return std::nullopt;
        const ColumnStore* target_store = resolve_store(target_rng->sheet_name, default_store, resolver);
        if (target_store == nullptr) return std::numeric_limits<double>::quiet_NaN();

        std::vector<CriteriaPair> pairs;
        for (size_t i = 1; i + 1 < args.size(); i += 2) {
            const auto cr_rng = parse_qualified_range(args[i]);
            if (!cr_rng.has_value()) return std::nullopt;
            const ColumnStore* cr_store = resolve_store(cr_rng->sheet_name, default_store, resolver);
            if (cr_store == nullptr) return std::numeric_limits<double>::quiet_NaN();
            pairs.push_back({cr_store, *cr_rng, resolve_criterion_text(args[i + 1], default_store, resolver)});
        }

        const size_t len = range_length(*target_rng);
        double total = 0.0;
        double best = 0.0;
        size_t count = 0;

        for (size_t idx = 0; idx < len; ++idx) {
            if (matches_all(pairs, idx)) {
                const auto [sc, sr] = offset_coord(*target_rng, idx);
                const auto val = target_store->get_cell(sc, sr);
                if (std::holds_alternative<double>(val)) {
                    const double d = std::get<double>(val);
                    if (count == 0) {
                        best = d;
                    } else if (op == TargetAggOp::Max) {
                        best = std::max(best, d);
                    } else if (op == TargetAggOp::Min) {
                        best = std::min(best, d);
                    }
                    total += d;
                    ++count;
                }
            }
        }

        if (op == TargetAggOp::Sum) return total;
        if (op == TargetAggOp::Average) {
            return (count > 0) ? (total / static_cast<double>(count)) : std::numeric_limits<double>::quiet_NaN();
        }
        return (count > 0) ? best : 0.0;
    }

    [[nodiscard]] static std::optional<double> eval_countifs(const std::vector<std::string_view>& args,
                                                             const ColumnStore& default_store,
                                                             const SheetResolver& resolver) {
        if (args.size() < 2 || (args.size() % 2 != 0)) return std::nullopt;

        std::vector<CriteriaPair> pairs;
        for (size_t i = 0; i + 1 < args.size(); i += 2) {
            const auto cr_rng = parse_qualified_range(args[i]);
            if (!cr_rng.has_value()) return std::nullopt;
            const ColumnStore* cr_store = resolve_store(cr_rng->sheet_name, default_store, resolver);
            if (cr_store == nullptr) return std::numeric_limits<double>::quiet_NaN();
            pairs.push_back({cr_store, *cr_rng, resolve_criterion_text(args[i + 1], default_store, resolver)});
        }

        const size_t len = range_length(pairs[0].range);
        size_t matched = 0;
        for (size_t idx = 0; idx < len; ++idx) {
            if (matches_all(pairs, idx)) ++matched;
        }
        return static_cast<double>(matched);
    }

    [[nodiscard]] static bool matches_all(const std::vector<CriteriaPair>& pairs, size_t idx) {
        for (const auto& p : pairs) {
            if (idx >= range_length(p.range)) return false;
            const auto [c, r] = offset_coord(p.range, idx);
            if (!cell_matches_criterion(p.store->get_cell(c, r), p.raw_criterion)) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] static bool cell_matches_criterion(const CellValue& cell, std::string_view crit) {
        crit = trim(crit);
        std::string_view op = "=";
        std::string_view rhs = crit;

        if (crit.starts_with(">=") || crit.starts_with("<=") || crit.starts_with("<>")) {
            op = crit.substr(0, 2);
            rhs = trim(crit.substr(2));
        } else if (crit.starts_with(">") || crit.starts_with("<") || crit.starts_with("=")) {
            op = crit.substr(0, 1);
            rhs = trim(crit.substr(1));
        }

        char* endp = nullptr;
        const std::string rhs_str(rhs);
        const double rhs_num = std::strtod(rhs_str.c_str(), &endp);
        const bool rhs_is_num = (endp != rhs_str.c_str() && *endp == '\0');

        if (std::holds_alternative<double>(cell) && rhs_is_num) {
            const double lhs = std::get<double>(cell);
            if (op == "=")  return std::abs(lhs - rhs_num) < 1e-9;
            if (op == "<>") return std::abs(lhs - rhs_num) >= 1e-9;
            if (op == ">")  return lhs > rhs_num;
            if (op == ">=") return lhs >= rhs_num;
            if (op == "<")  return lhs < rhs_num;
            if (op == "<=") return lhs <= rhs_num;
        }

        const std::string lhs_up = to_upper(cell_as_string(cell));
        const std::string rhs_up = to_upper(rhs);
        if (op == "<>") return lhs_up != rhs_up;
        if (!rhs_up.empty() && rhs_up.back() == '*') {
            return lhs_up.starts_with(rhs_up.substr(0, rhs_up.size() - 1));
        }
        return lhs_up == rhs_up;
    }

    [[nodiscard]] static std::string resolve_criterion_text(std::string_view token,
                                                            const ColumnStore& default_store,
                                                            const SheetResolver& resolver) {
        token = trim(token);
        if (token.size() >= 2 && token.front() == '"' && token.back() == '"') {
            return std::string(token.substr(1, token.size() - 2));
        }
        std::string_view sheet_part;
        std::string_view coord_part = token;
        if (const size_t bang = token.find('!'); bang != std::string_view::npos) {
            sheet_part = trim_quotes(trim(token.substr(0, bang)));
            coord_part = trim(token.substr(bang + 1));
        }
        if (const auto coord = parse_coord(coord_part); coord.has_value()) {
            if (const ColumnStore* st = resolve_store(sheet_part, default_store, resolver)) {
                return cell_as_string(st->get_cell(coord->col, coord->row));
            }
        }
        return std::string(token);
    }

    [[nodiscard]] static std::string cell_as_string(const CellValue& cell) {
        if (std::holds_alternative<std::string>(cell)) return std::get<std::string>(cell);
        if (std::holds_alternative<double>(cell)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
            return std::string(buf);
        }
        return {};
    }

    [[nodiscard]] static size_t range_length(const QualifiedRange& r) noexcept {
        if (r.start.col == r.end.col) return r.end.row - r.start.row + 1;
        return r.end.col - r.start.col + 1;
    }

    [[nodiscard]] static std::pair<uint32_t, size_t> offset_coord(const QualifiedRange& r, size_t idx) noexcept {
        if (r.start.col == r.end.col) return {r.start.col, r.start.row + idx};
        return {r.start.col + static_cast<uint32_t>(idx), r.start.row};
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
        bool in_quotes = false;
        int depth = 0;
        size_t start = 0;
        for (size_t i = 0; i < sv.size(); ++i) {
            const char ch = sv[i];
            if (ch == '"') in_quotes = !in_quotes;
            else if (!in_quotes) {
                if (ch == '(') ++depth;
                else if (ch == ')') --depth;
                else if (ch == ',' && depth == 0) {
                    out.push_back(sv.substr(start, i - start));
                    start = i + 1;
                }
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
