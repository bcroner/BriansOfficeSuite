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

class LookupFormulaEngine {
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

    [[nodiscard]] static std::optional<double> try_evaluate_numeric(std::string_view expr,
                                                                    const ColumnStore& default_store,
                                                                    const SheetResolver& resolver = nullptr) {
        const auto res = try_evaluate_cell(expr, default_store, resolver);
        if (!res.has_value()) return std::nullopt;
        if (std::holds_alternative<double>(*res)) return std::get<double>(*res);
        if (std::holds_alternative<std::string>(*res)) {
            const auto& s = std::get<std::string>(*res);
            char* endp = nullptr;
            const double d = std::strtod(s.c_str(), &endp);
            if (endp != s.c_str() && *endp == '\0') return d;
        }
        return std::numeric_limits<double>::quiet_NaN();
    }

    [[nodiscard]] static std::optional<CellValue> try_evaluate_cell(std::string_view expr,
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

        if (fn_name == "VLOOKUP") return eval_vlookup(args, default_store, resolver);
        if (fn_name == "XLOOKUP") return eval_xlookup(args, default_store, resolver);
        return std::nullopt;
    }

private:
    [[nodiscard]] static const ColumnStore* resolve_store(std::string_view sheet_name,
                                                          const ColumnStore& default_store,
                                                          const SheetResolver& resolver) {
        if (sheet_name.empty()) return &default_store;
        if (resolver) {
            if (const ColumnStore* s = resolver(sheet_name); s != nullptr) return s;
        }
        return nullptr;
    }

    [[nodiscard]] static std::optional<CellValue> eval_vlookup(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() < 3) return std::nullopt;
        const CellValue key = resolve_arg_value(args[0], default_store, resolver);
        const auto rng = parse_qualified_range(args[1]);
        if (!rng.has_value()) return std::nullopt;

        const ColumnStore* target_store = resolve_store(rng->sheet_name, default_store, resolver);
        if (target_store == nullptr) return std::string("#REF!");

        const int col_idx = std::atoi(std::string(trim(args[2])).c_str());
        if (col_idx < 1) return std::nullopt;
        const uint32_t target_col = rng->start.col + static_cast<uint32_t>(col_idx - 1);
        if (target_col > rng->end.col) return std::nullopt;

        bool approx_match = true;
        if (args.size() >= 4) {
            const std::string flag = to_upper(trim(args[3]));
            if (flag == "FALSE" || flag == "0") approx_match = false;
        }

        std::optional<size_t> best_row;
        for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
            const CellValue cand = target_store->get_cell(rng->start.col, r);
            if (cells_equal(key, cand)) {
                best_row = r;
                break;
            }
            if (approx_match && std::holds_alternative<double>(key) && std::holds_alternative<double>(cand)) {
                if (std::get<double>(cand) <= std::get<double>(key)) best_row = r;
            }
        }
        if (!best_row.has_value()) return std::string("#N/A");
        return target_store->get_cell(target_col, *best_row);
    }

    [[nodiscard]] static std::optional<CellValue> eval_xlookup(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() < 3) return std::nullopt;
        const CellValue key = resolve_arg_value(args[0], default_store, resolver);
        const auto lookup_rng = parse_qualified_range(args[1]);
        const auto return_rng = parse_qualified_range(args[2]);
        if (!lookup_rng.has_value() || !return_rng.has_value()) return std::nullopt;

        const ColumnStore* lookup_store = resolve_store(lookup_rng->sheet_name, default_store, resolver);
        const ColumnStore* return_store = resolve_store(return_rng->sheet_name, default_store, resolver);
        if (lookup_store == nullptr || return_store == nullptr) return std::string("#REF!");

        const bool vertical = (lookup_rng->start.col == lookup_rng->end.col);
        const size_t len = vertical
            ? (lookup_rng->end.row - lookup_rng->start.row + 1)
            : (lookup_rng->end.col - lookup_rng->start.col + 1);

        for (size_t i = 0; i < len; ++i) {
            const uint32_t lc = vertical ? lookup_rng->start.col : (lookup_rng->start.col + static_cast<uint32_t>(i));
            const size_t lr = vertical ? (lookup_rng->start.row + i) : lookup_rng->start.row;
            if (cells_equal(key, lookup_store->get_cell(lc, lr))) {
                const uint32_t rc = vertical ? return_rng->start.col : (return_rng->start.col + static_cast<uint32_t>(i));
                const size_t rr = vertical ? (return_rng->start.row + i) : return_rng->start.row;
                return return_store->get_cell(rc, rr);
            }
        }
        if (args.size() >= 4) return resolve_arg_value(args[3], default_store, resolver);
        return std::string("#N/A");
    }

    [[nodiscard]] static CellValue resolve_arg_value(std::string_view token,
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
            const ColumnStore* st = resolve_store(sheet_part, default_store, resolver);
            if (st != nullptr) return st->get_cell(coord->col, coord->row);
            return std::string("#REF!");
        }

        char* endp = nullptr;
        const std::string s(token);
        const double d = std::strtod(s.c_str(), &endp);
        if (endp != s.c_str() && *endp == '\0') return d;
        return s;
    }

    [[nodiscard]] static bool cells_equal(const CellValue& a, const CellValue& b) {
        if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
            return std::abs(std::get<double>(a) - std::get<double>(b)) < 1e-9;
        }
        if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
            return to_upper(std::get<std::string>(a)) == to_upper(std::get<std::string>(b));
        }
        return false;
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
