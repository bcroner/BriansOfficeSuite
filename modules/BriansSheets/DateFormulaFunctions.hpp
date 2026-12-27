#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class DateFormulaEngine {
public:
    using SheetResolver = std::function<const ColumnStore*(std::string_view sheet_name)>;

    struct CellCoord {
        uint32_t col{0};
        size_t row{0};
    };

    struct ParsedDate {
        int year{1970};
        unsigned month{1};
        unsigned day{1};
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

        if (fn == "DATE" && args.size() == 3) {
            const auto y = resolve_int(args[0], default_store, resolver);
            const auto m = resolve_int(args[1], default_store, resolver);
            const auto d = resolve_int(args[2], default_store, resolver);
            if (!y.has_value() || !m.has_value() || !d.has_value()) return std::nullopt;

            using namespace std::chrono;
            const year_month ym = year{*y} / January + months{*m - 1};
            const sys_days sd = sys_days{ym / day{1}} + days{*d - 1};
            const year_month_day ymd{sd};

            char buf[32];
            std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u",
                          static_cast<int>(ymd.year()),
                          static_cast<unsigned>(ymd.month()),
                          static_cast<unsigned>(ymd.day()));
            return std::string(buf);
        }

        if (fn == "TODAY" && (args.empty() || (args.size() == 1 && trim(args[0]).empty()))) {
            const std::time_t now_t = std::time(nullptr);
            std::tm local_tm{};
#if defined(_WIN32)
            localtime_s(&local_tm, &now_t);
#else
            localtime_r(&now_t, &local_tm);
#endif
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
                          local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday);
            return std::string(buf);
        }

        if (fn == "DATEDIF" && args.size() == 3) {
            const auto d1 = parse_date_string(resolve_text(args[0], default_store, resolver));
            const auto d2 = parse_date_string(resolve_text(args[1], default_store, resolver));
            const std::string unit = to_upper(trim(resolve_text(args[2], default_store, resolver)));
            if (!d1.has_value() || !d2.has_value()) return std::nullopt;

            using namespace std::chrono;
            const sys_days sd1 = sys_days{year{d1->year} / month{d1->month} / day{d1->day}};
            const sys_days sd2 = sys_days{year{d2->year} / month{d2->month} / day{d2->day}};
            const int total_days = static_cast<int>((sd2 - sd1).count());
            if (total_days < 0) return std::nullopt;

            if (unit == "D") return static_cast<double>(total_days);
            if (unit == "Y") {
                int years = d2->year - d1->year;
                if (d2->month < d1->month || (d2->month == d1->month && d2->day < d1->day)) --years;
                return static_cast<double>(std::max(0, years));
            }
            if (unit == "M") {
                int months_diff = (d2->year - d1->year) * 12 + (static_cast<int>(d2->month) - static_cast<int>(d1->month));
                if (d2->day < d1->day) --months_diff;
                return static_cast<double>(std::max(0, months_diff));
            }
            return std::nullopt;
        }

        if ((fn == "YEAR" || fn == "MONTH" || fn == "DAY") && args.size() == 1) {
            const std::string date_str = resolve_text(args[0], default_store, resolver);
            const auto pd = parse_date_string(date_str);
            if (!pd.has_value()) return std::nullopt;
            if (fn == "YEAR")  return static_cast<double>(pd->year);
            if (fn == "MONTH") return static_cast<double>(pd->month);
            return static_cast<double>(pd->day);
        }

        return std::nullopt;
    }

private:
    [[nodiscard]] static std::optional<ParsedDate> parse_date_string(std::string_view sv) {
        sv = trim(sv);
        int y = 0, m = 0, d = 0;
        if (std::sscanf(std::string(sv).c_str(), "%d-%d-%d", &y, &m, &d) == 3 && y >= 1000 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
            return ParsedDate{y, static_cast<unsigned>(m), static_cast<unsigned>(d)};
        }
        if (std::sscanf(std::string(sv).c_str(), "%d/%d/%d", &m, &d, &y) == 3 && y >= 1000 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
            return ParsedDate{y, static_cast<unsigned>(m), static_cast<unsigned>(d)};
        }
        return std::nullopt;
    }

    [[nodiscard]] static std::optional<int> resolve_int(std::string_view token,
                                                        const ColumnStore& default_store,
                                                        const SheetResolver& resolver) {
        const std::string s = resolve_text(token, default_store, resolver);
        char* endp = nullptr;
        const double v = std::strtod(s.c_str(), &endp);
        if (endp != s.c_str() && *endp == '\0') return static_cast<int>(std::trunc(v));
        return std::nullopt;
    }

    [[nodiscard]] static std::string resolve_text(std::string_view token,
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
            if (st == nullptr) return {};
            const auto cell = st->get_cell(coord->col, coord->row);
            if (std::holds_alternative<std::string>(cell)) return std::get<std::string>(cell);
            if (std::holds_alternative<double>(cell)) {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
                return std::string(buf);
            }
            return {};
        }
        return std::string(token);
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
