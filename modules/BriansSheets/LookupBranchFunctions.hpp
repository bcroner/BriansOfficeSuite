#pragma once
#include "ColumnStore.hpp"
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

class LookupBranchEngine {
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

        const std::string fn = to_upper(trim(expr.substr(0, open_p)));
        const std::string_view inner = expr.substr(open_p + 1, expr.size() - open_p - 2);
        const auto args = split_args(inner);

        if (fn == "CHOOSE" && args.size() >= 2) {
            const auto idx_val = resolve_value(args[0], default_store, resolver);
            const auto idx_num = as_number(idx_val);
            if (!idx_num.has_value()) return std::nullopt;
            const int idx1 = static_cast<int>(std::trunc(*idx_num));
            if (idx1 < 1 || static_cast<size_t>(idx1) >= args.size()) return std::nullopt;
            return resolve_value(args[static_cast<size_t>(idx1)], default_store, resolver);
        }

        if (fn == "SWITCH" && args.size() >= 3) {
            const CellValue target = resolve_value(args[0], default_store, resolver);
            size_t i = 1;
            while (i + 1 < args.size()) {
                const CellValue cand = resolve_value(args[i], default_store, resolver);
                if (values_equal(target, cand)) {
                    return resolve_value(args[i + 1], default_store, resolver);
                }
                i += 2;
            }
            if (i < args.size()) {
                return resolve_value(args[i], default_store, resolver);
            }
            return std::nullopt;
        }

        return std::nullopt;
    }

private:
    [[nodiscard]] static CellValue resolve_value(std::string_view token,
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
            const ColumnStore* st = sheet_part.empty()
                ? &default_store
                : (resolver ? resolver(sheet_part) : nullptr);
            if (st == nullptr) return std::monostate{};
            return st->get_cell(coord->col, coord->row);
        }

        char* endp = nullptr;
        const std::string s(token);
        const double v = std::strtod(s.c_str(), &endp);
        if (endp != s.c_str() && *endp == '\0') return v;

        return std::string(token);
    }

    [[nodiscard]] static std::optional<double> as_number(const CellValue& v) {
        if (std::holds_alternative<double>(v)) return std::get<double>(v);
        if (std::holds_alternative<std::string>(v)) {
            const std::string& s = std::get<std::string>(v);
            char* endp = nullptr;
            const double d = std::strtod(s.c_str(), &endp);
            if (endp != s.c_str() && *endp == '\0') return d;
        }
        return std::nullopt;
    }

    [[nodiscard]] static bool values_equal(const CellValue& a, const CellValue& b) {
        const auto na = as_number(a);
        const auto nb = as_number(b);
        if (na.has_value() && nb.has_value()) {
            return std::abs(*na - *nb) < 1e-9;
        }
        return as_text(a) == as_text(b);
    }

    [[nodiscard]] static std::string as_text(const CellValue& v) {
        if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
        if (std::holds_alternative<double>(v)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.12g", std::get<double>(v));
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
