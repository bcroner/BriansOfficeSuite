#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace bos::sheets {

enum class NumberStyleKind : uint8_t {
    General    = 0,
    Currency   = 1, // e.g., $1,250.00
    Percentage = 2, // e.g., 42.50%
    Scientific = 3, // e.g., 1.25e+04
    Fixed      = 4  // e.g., 3.14
};

struct CellNumberFormat {
    NumberStyleKind kind{NumberStyleKind::General};
    uint8_t decimal_places{2};
    char currency_symbol{'$'};
};

class CellNumberFormatter {
public:
    [[nodiscard]] static std::string format(double value, const CellNumberFormat& fmt) {
        if (std::isnan(value)) return "NaN";
        if (std::isinf(value)) return value < 0 ? "-Inf" : "Inf";

        const int decimals = static_cast<int>(std::min<uint8_t>(fmt.decimal_places, 6));
        char buf[64];

        switch (fmt.kind) {
            case NumberStyleKind::Currency: {
                const bool neg = value < 0.0;
                const double abs_v = std::abs(value);
                std::snprintf(buf, sizeof(buf), "%.*f", decimals, abs_v);
                std::string num_str = insert_thousands_commas(buf);
                std::string out;
                if (neg) out.push_back('-');
                out.push_back(fmt.currency_symbol);
                out += num_str;
                return out;
            }
            case NumberStyleKind::Percentage: {
                std::snprintf(buf, sizeof(buf), "%.*f%%", decimals, value * 100.0);
                return std::string(buf);
            }
            case NumberStyleKind::Scientific: {
                std::snprintf(buf, sizeof(buf), "%.*e", decimals, value);
                return std::string(buf);
            }
            case NumberStyleKind::Fixed: {
                std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
                return insert_thousands_commas(buf);
            }
            case NumberStyleKind::General:
            default: {
                std::snprintf(buf, sizeof(buf), "%.6g", value);
                return std::string(buf);
            }
        }
    }

private:
    [[nodiscard]] static std::string insert_thousands_commas(const char* raw) {
        std::string s(raw);
        const size_t dot = s.find('.');
        const size_t int_end = (dot == std::string::npos) ? s.size() : dot;
        if (int_end <= 3) return s;

        std::string out;
        out.reserve(s.size() + int_end / 3);
        for (size_t i = 0; i < int_end; ++i) {
            if (i > 0 && (int_end - i) % 3 == 0) out.push_back(',');
            out.push_back(s[i]);
        }
        out.append(s.substr(int_end));
        return out;
    }
};

} // namespace bos::sheets
