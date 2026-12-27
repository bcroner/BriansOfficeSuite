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

class MathFormulaEngine {
public:
    using SheetResolver = std::function<const ColumnStore*(std::string_view sheet_name)>;

    struct CellCoord {
        uint32_t col{0};
        size_t row{0};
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

        if (fn == "ABS" && args.size() == 1) {
            const auto x = resolve_number(args[0], default_store, resolver);
            return x.has_value() ? std::optional<double>(std::abs(*x)) : std::nullopt;
        }
        if (fn == "ROUND" && args.size() == 2) {
            const auto x = resolve_number(args[0], default_store, resolver);
            const auto d = resolve_number(args[1], default_store, resolver);
            if (!x.has_value() || !d.has_value()) return std::nullopt;
            const double scale = std::pow(10.0, std::trunc(*d));
            return std::round(*x * scale) / scale;
        }
        if (fn == "FLOOR" && (args.size() == 1 || args.size() == 2)) {
            const auto x = resolve_number(args[0], default_store, resolver);
            const double sig = (args.size() == 2) ? resolve_number(args[1], default_store, resolver).value_or(1.0) : 1.0;
            if (!x.has_value() || std::abs(sig) < 1e-12) return std::nullopt;
            return std::floor(*x / sig) * sig;
        }
        if (fn == "CEILING" && (args.size() == 1 || args.size() == 2)) {
            const auto x = resolve_number(args[0], default_store, resolver);
            const double sig = (args.size() == 2) ? resolve_number(args[1], default_store, resolver).value_or(1.0) : 1.0;
            if (!x.has_value() || std::abs(sig) < 1e-12) return std::nullopt;
            return std::ceil(*x / sig) * sig;
        }
        return std::nullopt;
    }

private:
    [[nodiscard]] static std::optional<double> resolve_number(std::string_view token,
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
            const ColumnStore* st = sheet_part.empty()
                ? &default_store
                : (resolver ? resolver(sheet_part) : nullptr);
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
