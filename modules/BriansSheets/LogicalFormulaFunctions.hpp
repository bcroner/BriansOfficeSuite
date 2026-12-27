#pragma once
#include "ColumnStore.hpp"
#include "ConditionalAggFunctions.hpp"
#include "LookupFunctions.hpp"
#include "TextFormulaFunctions.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class LogicalFormulaEngine {
public:
    using SheetResolver = std::function<const ColumnStore*(std::string_view sheet_name)>;

    struct CellCoord {
        uint32_t col{0};
        size_t row{0};
    };

    [[nodiscard]] static std::optional<CellValue> try_evaluate(std::string_view expr,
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

        if (fn_name == "IF")      return eval_if(args, default_store, resolver);
        if (fn_name == "IFERROR") return eval_iferror(args, default_store, resolver);
        if (fn_name == "AND" || fn_name == "OR" || fn_name == "NOT") {
            return eval_condition(expr, default_store, resolver) ? std::string("TRUE") : std::string("FALSE");
        }
        return std::nullopt;
    }

private:
    [[nodiscard]] static std::optional<CellValue> eval_if(const std::vector<std::string_view>& args,
                                                          const ColumnStore& default_store,
                                                          const SheetResolver& resolver) {
        if (args.size() < 2 || args.size() > 3) return std::nullopt;
        if (eval_condition(args[0], default_store, resolver)) {
            return eval_branch_value(args[1], default_store, resolver);
        }
        if (args.size() == 3) {
            return eval_branch_value(args[2], default_store, resolver);
        }
        return std::string("FALSE");
    }

    [[nodiscard]] static std::optional<CellValue> eval_iferror(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() != 2) return std::nullopt;
        const CellValue primary = eval_branch_value(args[0], default_store, resolver);
        if (is_error_cell(primary)) {
            return eval_branch_value(args[1], default_store, resolver);
        }
        return primary;
    }

    [[nodiscard]] static bool is_error_cell(const CellValue& v) {
        if (std::holds_alternative<double>(v)) {
            const double d = std::get<double>(v);
            return std::isnan(d) || std::isinf(d);
        }
        if (std::holds_alternative<std::string>(v)) {
            const std::string s = to_upper(trim(std::get<std::string>(v)));
            return s == "#N/A" || s == "#REF!" || s == "#DIV/0!" || s == "#VALUE!" || s == "#ERROR!";
        }
        return false;
    }

    [[nodiscard]] static bool eval_condition(std::string_view cond_expr,
                                             const ColumnStore& default_store,
                                             const SheetResolver& resolver) {
        cond_expr = trim(cond_expr);
        if (!cond_expr.empty() && cond_expr.front() == '=') {
            cond_expr = trim(cond_expr.substr(1));
        }
        const std::string up = to_upper(cond_expr);
        if (up == "TRUE") return true;
        if (up == "FALSE") return false;

        if (const size_t open_p = cond_expr.find('('); open_p != std::string_view::npos && cond_expr.back() == ')') {
            const std::string fn = to_upper(trim(cond_expr.substr(0, open_p)));
            const std::string_view inner = cond_expr.substr(open_p + 1, cond_expr.size() - open_p - 2);
            const auto sub_args = split_args(inner);
            if (fn == "AND" && !sub_args.empty()) {
                for (const auto& sa : sub_args) {
                    if (!eval_condition(sa, default_store, resolver)) return false;
                }
                return true;
            }
            if (fn == "OR" && !sub_args.empty()) {
                for (const auto& sa : sub_args) {
                    if (eval_condition(sa, default_store, resolver)) return true;
                }
                return false;
            }
            if (fn == "NOT" && sub_args.size() == 1) {
                return !eval_condition(sub_args[0], default_store, resolver);
            }
        }

        bool in_quotes = false;
        int depth = 0;
        size_t op_pos = std::string_view::npos;
        size_t op_len = 0;

        for (size_t i = 0; i < cond_expr.size(); ++i) {
            const char ch = cond_expr[i];
            if (ch == '"') in_quotes = !in_quotes;
            else if (!in_quotes) {
                if (ch == '(') ++depth;
                else if (ch == ')') --depth;
                else if (depth == 0) {
                    const std::string_view rem = cond_expr.substr(i);
                    if (rem.starts_with(">=") || rem.starts_with("<=") || rem.starts_with("<>") || rem.starts_with("!=")) {
                        op_pos = i; op_len = 2; break;
                    }
                    if (ch == '=' || ch == '>' || ch == '<') {
                        op_pos = i; op_len = 1; break;
                    }
                }
            }
        }

        if (op_pos == std::string_view::npos) {
            const CellValue val = eval_branch_value(cond_expr, default_store, resolver);
            if (std::holds_alternative<double>(val)) return std::abs(std::get<double>(val)) >= 1e-9;
            if (std::holds_alternative<std::string>(val)) return to_upper(std::get<std::string>(val)) == "TRUE";
            return false;
        }

        const CellValue lhs = eval_branch_value(cond_expr.substr(0, op_pos), default_store, resolver);
        const std::string_view op = cond_expr.substr(op_pos, op_len);
        const CellValue rhs = eval_branch_value(cond_expr.substr(op_pos + op_len), default_store, resolver);

        if (std::holds_alternative<double>(lhs) && std::holds_alternative<double>(rhs)) {
            const double a = std::get<double>(lhs);
            const double b = std::get<double>(rhs);
            if (op == "=")  return std::abs(a - b) < 1e-9;
            if (op == "<>" || op == "!=") return std::abs(a - b) >= 1e-9;
            if (op == ">")  return a > b;
            if (op == ">=") return a >= b;
            if (op == "<")  return a < b;
            if (op == "<=") return a <= b;
        }

        const std::string sa = to_upper(cell_to_string(lhs));
        const std::string sb = to_upper(cell_to_string(rhs));
        if (op == "=")  return sa == sb;
        if (op == "<>" || op == "!=") return sa != sb;
        if (op == ">")  return sa > sb;
        if (op == ">=") return sa >= sb;
        if (op == "<")  return sa < sb;
        if (op == "<=") return sa <= sb;
        return false;
    }

    [[nodiscard]] static CellValue eval_branch_value(std::string_view token,
                                                     const ColumnStore& default_store,
                                                     const SheetResolver& resolver) {
        token = trim(token);
        if (token.empty()) return std::monostate{};

        if (token.find('(') != std::string_view::npos && token.back() == ')') {
            const std::string sub_formula = (token.front() == '=') ? std::string(token) : ("=" + std::string(token));
            if (const auto nested_if = try_evaluate(sub_formula, default_store, resolver); nested_if.has_value()) {
                return *nested_if;
            }
            if (const auto lk = LookupFormulaEngine::try_evaluate_cell(sub_formula, default_store, resolver); lk.has_value()) {
                return *lk;
            }
            if (const auto agg = ConditionalAggEngine::try_evaluate(sub_formula, default_store, resolver); agg.has_value()) {
                return *agg;
            }
            if (const auto txt = TextFormulaEngine::try_evaluate(sub_formula, default_store, resolver); txt.has_value()) {
                return *txt;
            }
        }

        if (const size_t slash = token.find('/'); slash != std::string_view::npos && token.front() != '"') {
            const CellValue num_v = eval_branch_value(token.substr(0, slash), default_store, resolver);
            const CellValue den_v = eval_branch_value(token.substr(slash + 1), default_store, resolver);
            if (std::holds_alternative<double>(num_v) && std::holds_alternative<double>(den_v)) {
                const double den = std::get<double>(den_v);
                if (std::abs(den) < 1e-12) return std::string("#DIV/0!");
                return std::get<double>(num_v) / den;
            }
        }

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
            const ColumnStore* st = sheet_part.empty()
                ? &default_store
                : (resolver ? resolver(sheet_part) : nullptr);
            if (st == nullptr) return std::string("#REF!");
            return st->get_cell(coord->col, coord->row);
        }

        char* endp = nullptr;
        const std::string s(token);
        const double d = std::strtod(s.c_str(), &endp);
        if (endp != s.c_str() && *endp == '\0') return d;
        return s;
    }

    [[nodiscard]] static std::string cell_to_string(const CellValue& cell) {
        if (std::holds_alternative<std::string>(cell)) return std::get<std::string>(cell);
        if (std::holds_alternative<double>(cell)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
            return std::string(buf);
        }
        return {};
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
