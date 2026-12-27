#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class TextFormulaEngine {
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

    // Evaluates =TEXTJOIN(...) or =CONCAT(...); returns std::nullopt for other formulas
    [[nodiscard]] static std::optional<std::string> try_evaluate(std::string_view expr,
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

        if (fn_name == "TEXTJOIN") return eval_textjoin(args, default_store, resolver);
        if (fn_name == "CONCAT")   return eval_concat(args, default_store, resolver);
        return std::nullopt;
    }

private:
    // =TEXTJOIN(delimiter, ignore_empty, text1, [text2], ...)
    [[nodiscard]] static std::optional<std::string> eval_textjoin(const std::vector<std::string_view>& args,
                                                                  const ColumnStore& default_store,
                                                                  const SheetResolver& resolver) {
        if (args.size() < 3) return std::nullopt;

        const std::string delim = resolve_single_text(args[0], default_store, resolver);
        const std::string flag = to_upper(trim(args[1]));
        const bool ignore_empty = !(flag == "FALSE" || flag == "0");

        std::string out;
        bool first_emitted = true;
        for (size_t i = 2; i < args.size(); ++i) {
            for (const auto& item : expand_arg_items(args[i], default_store, resolver)) {
                if (ignore_empty && item.empty()) continue;
                if (!first_emitted) out += delim;
                out += item;
                first_emitted = false;
            }
        }
        return out;
    }

    // =CONCAT(text1, [text2], ...)
    [[nodiscard]] static std::optional<std::string> eval_concat(const std::vector<std::string_view>& args,
                                                                const ColumnStore& default_store,
                                                                const SheetResolver& resolver) {
        if (args.empty()) return std::nullopt;
        std::string out;
        for (const auto& arg : args) {
            for (const auto& item : expand_arg_items(arg, default_store, resolver)) {
                out += item;
            }
        }
        return out;
    }

    [[nodiscard]] static std::vector<std::string> expand_arg_items(std::string_view token,
                                                                   const ColumnStore& default_store,
                                                                   const SheetResolver& resolver) {
        token = trim(token);
        if (token.size() >= 2 && token.front() == '"' && token.back() == '"') {
            return {std::string(token.substr(1, token.size() - 2))};
        }

        if (const auto rng = parse_qualified_range(token); rng.has_value()) {
            const ColumnStore* st = resolve_store(rng->sheet_name, default_store, resolver);
            if (st == nullptr) return {"#REF!"};
            std::vector<std::string> items;
            for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
                for (uint32_t c = rng->start.col; c <= rng->end.col; ++c) {
                    items.push_back(cell_as_string(st->get_cell(c, r)));
                }
            }
            return items;
        }

        return {resolve_single_text(token, default_store, resolver)};
    }

    [[nodiscard]] static std::string resolve_single_text(std::string_view token,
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
            if (st == nullptr) return "#REF!";
            return cell_as_string(st->get_cell(coord->col, coord->row));
        }
        return std::string(token);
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

    [[nodiscard]] static std::string cell_as_string(const CellValue& cell) {
        if (std::holds_alternative<std::string>(cell)) return std::get<std::string>(cell);
        if (std::holds_alternative<double>(cell)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
            return std::string(buf);
        }
        return {};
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
