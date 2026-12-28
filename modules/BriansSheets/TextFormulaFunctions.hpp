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
        if (fn_name == "TRIM")       return eval_trim(args, default_store, resolver);
        if (fn_name == "SUBSTITUTE") return eval_substitute(args, default_store, resolver);
        if (fn_name == "REPLACE")    return eval_replace(args, default_store, resolver);
        if (fn_name == "UPPER")   return eval_upper(args, default_store, resolver);
        if (fn_name == "LOWER")   return eval_lower(args, default_store, resolver);
        if (fn_name == "FIND")     return eval_find_or_search(args, default_store, resolver, true);
        if (fn_name == "SEARCH") return eval_find_or_search(args, default_store, resolver, false);
        if (fn_name == "PROPER") return eval_proper(args, default_store, resolver);
        if (fn_name == "EXACT")   return eval_exact(args, default_store, resolver);
        if (fn_name == "REPT")     return eval_rept(args, default_store, resolver);
        if (fn_name == "ROMAN")  return eval_roman(args, default_store, resolver);
        if (fn_name == "ARABIC") return eval_arabic(args, default_store, resolver);
        return std::nullopt;
    }

private:
    [[nodiscard]] static std::optional<std::string> eval_roman(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        const std::string raw = resolve_single_text(args[0], default_store, resolver);
        char* endp = nullptr;
        const long val = std::strtol(raw.c_str(), &endp, 10);
        if (endp == raw.c_str() || val < 0 || val > 3999) return std::nullopt;
        if (val == 0) return std::string{};

        static constexpr int kVals[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
        static constexpr const char* kSyms[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
        int n = static_cast<int>(val);
        std::string out;
        for (size_t i = 0; i < 13; ++i) {
            while (n >= kVals[i]) {
                out += kSyms[i];
                n -= kVals[i];
            }
        }
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_arabic(const std::vector<std::string_view>& args,
                                                                const ColumnStore& default_store,
                                                                const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        std::string s = resolve_single_text(args[0], default_store, resolver);
        size_t l = 0;
        while (l < s.size() && std::isspace(static_cast<unsigned char>(s[l]))) ++l;
        size_t r = s.size();
        while (r > l && std::isspace(static_cast<unsigned char>(s[r - 1]))) --r;
        s = s.substr(l, r - l);
        if (s.empty()) return std::string("0");

        int sign = 1;
        size_t idx = 0;
        if (s[0] == '-') {
            sign = -1;
            idx = 1;
        }
        auto val_of = [](char c) -> int {
            switch (static_cast<char>(std::toupper(static_cast<unsigned char>(c)))) {
                case 'I': return 1;
                case 'V': return 5;
                case 'X': return 10;
                case 'L': return 50;
                case 'C': return 100;
                case 'D': return 500;
                case 'M': return 1000;
                default:  return 0;
            }
        };

        int total = 0;
        for (size_t i = idx; i < s.size(); ++i) {
            const int v1 = val_of(s[i]);
            if (v1 == 0) return std::nullopt;
            if (i + 1 < s.size()) {
                const int v2 = val_of(s[i + 1]);
                if (v2 > v1) {
                    total += (v2 - v1);
                    ++i;
                    continue;
                }
            }
            total += v1;
        }
        return std::to_string(sign * total);
    }

    [[nodiscard]] static std::optional<std::string> eval_proper(const std::vector<std::string_view>& args,
                                                                const ColumnStore& default_store,
                                                                const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        std::string out = resolve_single_text(args[0], default_store, resolver);
        bool new_word = true;
        for (size_t i = 0; i < out.size(); ++i) {
            const unsigned char ch = static_cast<unsigned char>(out[i]);
            if (std::isalpha(ch)) {
                out[i] = new_word
                    ? static_cast<char>(std::toupper(ch))
                    : static_cast<char>(std::tolower(ch));
                new_word = false;
            } else {
                new_word = true;
            }
        }
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_exact(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() != 2) return std::nullopt;
        const std::string a = resolve_single_text(args[0], default_store, resolver);
        const std::string b = resolve_single_text(args[1], default_store, resolver);
        return (a == b) ? std::string("1") : std::string("0");
    }

    [[nodiscard]] static std::optional<std::string> eval_rept(const std::vector<std::string_view>& args,
                                                              const ColumnStore& default_store,
                                                              const SheetResolver& resolver) {
        if (args.size() != 2) return std::nullopt;
        const std::string unit = resolve_single_text(args[0], default_store, resolver);
        const int times = std::atoi(resolve_single_text(args[1], default_store, resolver).c_str());
        if (times < 0 || times > 10000) return std::nullopt;
        std::string out;
        out.reserve(unit.size() * static_cast<size_t>(times));
        for (int i = 0; i < times; ++i) out.append(unit);
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_upper(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        std::string out = resolve_single_text(args[0], default_store, resolver);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_lower(const std::vector<std::string_view>& args,
                                                               const ColumnStore& default_store,
                                                               const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        std::string out = resolve_single_text(args[0], default_store, resolver);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_find_or_search(const std::vector<std::string_view>& args,
                                                                        const ColumnStore& default_store,
                                                                        const SheetResolver& resolver,
                                                                        bool case_sensitive) {
        if (args.size() != 2 && args.size() != 3) return std::nullopt;
        std::string needle = resolve_single_text(args[0], default_store, resolver);
        std::string haystack = resolve_single_text(args[1], default_store, resolver);
        int start_1 = 1;
        if (args.size() == 3) {
            start_1 = std::atoi(resolve_single_text(args[2], default_store, resolver).c_str());
            if (start_1 < 1) return std::nullopt;
        }
        const size_t start_0 = static_cast<size_t>(start_1 - 1);
        if (start_0 > haystack.size()) return std::nullopt;

        if (!case_sensitive) {
            std::transform(needle.begin(), needle.end(), needle.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        }
        const size_t pos = haystack.find(needle, start_0);
        if (pos == std::string::npos) return std::nullopt;
        return std::to_string(pos + 1);
    }

    [[nodiscard]] static std::optional<std::string> eval_trim(const std::vector<std::string_view>& args,
                                                              const ColumnStore& default_store,
                                                              const SheetResolver& resolver) {
        if (args.size() != 1) return std::nullopt;
        const std::string raw = resolve_single_text(args[0], default_store, resolver);
        std::string out;
        out.reserve(raw.size());
        bool prev_space = true;
        for (unsigned char ch : raw) {
            if (std::isspace(ch)) {
                if (!prev_space) {
                    out.push_back(' ');
                    prev_space = true;
                }
            } else {
                out.push_back(static_cast<char>(ch));
                prev_space = false;
            }
        }
        if (!out.empty() && out.back() == ' ') out.pop_back();
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_substitute(const std::vector<std::string_view>& args,
                                                                    const ColumnStore& default_store,
                                                                    const SheetResolver& resolver) {
        if (args.size() != 3 && args.size() != 4) return std::nullopt;
        const std::string text = resolve_single_text(args[0], default_store, resolver);
        const std::string old_t = resolve_single_text(args[1], default_store, resolver);
        const std::string new_t = resolve_single_text(args[2], default_store, resolver);
        if (old_t.empty()) return text;

        int target_inst = 0;
        if (args.size() == 4) {
            target_inst = std::atoi(resolve_single_text(args[3], default_store, resolver).c_str());
            if (target_inst < 1) return std::nullopt;
        }

        std::string out;
        out.reserve(text.size());
        size_t pos = 0;
        int inst = 0;
        while (pos <= text.size()) {
            const size_t found = text.find(old_t, pos);
            if (found == std::string::npos) {
                out.append(text.substr(pos));
                break;
            }
            ++inst;
            out.append(text.substr(pos, found - pos));
            if (target_inst == 0 || inst == target_inst) {
                out.append(new_t);
            } else {
                out.append(old_t);
            }
            pos = found + old_t.size();
        }
        return out;
    }

    [[nodiscard]] static std::optional<std::string> eval_replace(const std::vector<std::string_view>& args,
                                                                 const ColumnStore& default_store,
                                                                 const SheetResolver& resolver) {
        if (args.size() != 4) return std::nullopt;
        const std::string old_t = resolve_single_text(args[0], default_store, resolver);
        const int start_1 = std::atoi(resolve_single_text(args[1], default_store, resolver).c_str());
        const int num_chars = std::atoi(resolve_single_text(args[2], default_store, resolver).c_str());
        const std::string new_t = resolve_single_text(args[3], default_store, resolver);
        if (start_1 < 1 || num_chars < 0) return std::nullopt;

        const size_t idx0 = std::min<size_t>(old_t.size(), static_cast<size_t>(start_1 - 1));
        const size_t del_len = std::min<size_t>(old_t.size() - idx0, static_cast<size_t>(num_chars));
        std::string out = old_t;
        out.replace(idx0, del_len, new_t);
        return out;
    }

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
