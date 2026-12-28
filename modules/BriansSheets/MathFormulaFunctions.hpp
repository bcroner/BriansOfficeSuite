#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <random>
#include <numeric>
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

    // Evaluates =ABS(x), =SQRT(x), =POWER(base, exp), or =MOD(number, divisor)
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
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            return std::abs(*x);
        }

        if (fn == "SQRT" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value() || *x < 0.0) return std::nullopt;
            return std::sqrt(*x);
        }

        if (fn == "POWER" && args.size() == 2) {
            const auto base = resolve_scalar_number(args[0], default_store, resolver);
            const auto exp  = resolve_scalar_number(args[1], default_store, resolver);
            if (!base.has_value() || !exp.has_value()) return std::nullopt;
            const double res = std::pow(*base, *exp);
            if (!std::isfinite(res)) return std::nullopt;
            return res;
        }

        if (fn == "MOD" && args.size() == 2) {
            const auto num = resolve_scalar_number(args[0], default_store, resolver);
            const auto div = resolve_scalar_number(args[1], default_store, resolver);
            if (!num.has_value() || !div.has_value() || std::abs(*div) < 1e-15) return std::nullopt;
            return (*num) - (*div) * std::floor((*num) / (*div));
        }

        if ((fn == "ROUNDUP" || fn == "ROUNDDOWN") && args.size() == 2) {
            const auto num = resolve_scalar_number(args[0], default_store, resolver);
            const auto dig = resolve_scalar_number(args[1], default_store, resolver);
            if (!num.has_value() || !dig.has_value()) return std::nullopt;

            const double d = std::trunc(*dig);
            const double scale = std::pow(10.0, d);
            if (!std::isfinite(scale) || scale == 0.0) return std::nullopt;

            const double scaled = (*num) * scale;
            const double rounded = (fn == "ROUNDUP")
                ? ((*num >= 0.0) ? std::ceil(scaled - 1e-12) : std::floor(scaled + 1e-12))
                : ((*num >= 0.0) ? std::floor(scaled + 1e-12) : std::ceil(scaled - 1e-12));
            return rounded / scale;
        }

        if ((fn == "CEILING" || fn == "CEILING.MATH" || fn == "FLOOR" || fn == "FLOOR.MATH") &&
            (args.size() == 1 || args.size() == 2)) {
            const auto num = resolve_scalar_number(args[0], default_store, resolver);
            const double sig = (args.size() == 2)
                ? resolve_scalar_number(args[1], default_store, resolver).value_or(1.0)
                : 1.0;
            if (!num.has_value() || std::abs(sig) < 1e-15) return std::nullopt;

            const bool is_ceil = (fn == "CEILING" || fn == "CEILING.MATH");
            if (is_ceil) {
                return std::ceil((*num) / sig - 1e-12) * sig;
            }
            return std::floor((*num) / sig + 1e-12) * sig;
        }

        if (fn == "PI" && (args.empty() || (args.size() == 1 && trim(args[0]).empty()))) {
            return 3.14159265358979323846;
        }

        if ((fn == "SIN" || fn == "COS" || fn == "TAN") && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            if (fn == "SIN") return std::sin(*x);
            if (fn == "COS") return std::cos(*x);
            return std::tan(*x);
        }

        if (fn == "EXP" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            const double res = std::exp(*x);
            return std::isfinite(res) ? std::optional<double>(res) : std::nullopt;
        }

        if (fn == "LN" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value() || *x <= 0.0) return std::nullopt;
            return std::log(*x);
        }

        if (fn == "LOG10" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value() || *x <= 0.0) return std::nullopt;
            return std::log10(*x);
        }

        if (fn == "LOG" && (args.size() == 1 || args.size() == 2)) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            const double base = (args.size() == 2)
                ? resolve_scalar_number(args[1], default_store, resolver).value_or(10.0)
                : 10.0;
            if (!x.has_value() || *x <= 0.0 || base <= 0.0 || std::abs(base - 1.0) < 1e-12) return std::nullopt;
            return std::log(*x) / std::log(base);
        }

        if ((fn == "DEGREES" || fn == "RADIANS") && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            constexpr double kPi = 3.14159265358979323846;
            if (fn == "DEGREES") return (*x) * (180.0 / kPi);
            return (*x) * (kPi / 180.0);
        }

        if ((fn == "ASIN" || fn == "ACOS" || fn == "ATAN") && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            if (fn == "ASIN") {
                if (*x < -1.0 || *x > 1.0) return std::nullopt;
                return std::asin(*x);
            }
            if (fn == "ACOS") {
                if (*x < -1.0 || *x > 1.0) return std::nullopt;
                return std::acos(*x);
            }
            return std::atan(*x);
        }

        if (fn == "FACT" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value() || *x < 0.0 || *x > 170.0) return std::nullopt;
            const int n = static_cast<int>(std::trunc(*x));
            double res = 1.0;
            for (int i = 2; i <= n; ++i) res *= static_cast<double>(i);
            return res;
        }

        if ((fn == "COMBIN" || fn == "PERMUT") && args.size() == 2) {
            const auto n_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto k_opt = resolve_scalar_number(args[1], default_store, resolver);
            if (!n_opt.has_value() || !k_opt.has_value()) return std::nullopt;
            const int n = static_cast<int>(std::trunc(*n_opt));
            const int k = static_cast<int>(std::trunc(*k_opt));
            if (n < 0 || k < 0 || k > n) return std::nullopt;

            if (fn == "PERMUT") {
                double res = 1.0;
                for (int i = 0; i < k; ++i) {
                    res *= static_cast<double>(n - i);
                }
                return std::isfinite(res) ? std::optional<double>(res) : std::nullopt;
            }

            const int r = std::min(k, n - k);
            double res = 1.0;
            for (int i = 1; i <= r; ++i) {
                res = (res * static_cast<double>(n - r + i)) / static_cast<double>(i);
            }
            return std::isfinite(res) ? std::optional<double>(res) : std::nullopt;
        }

        if ((fn == "GCD" || fn == "LCM") && !args.empty()) {
            std::vector<uint64_t> nums;
            for (std::string_view arg : args) {
                const auto v = resolve_scalar_number(arg, default_store, resolver);
                if (!v.has_value() || *v < 0.0 || *v > 9007199254740991.0) return std::nullopt;
                nums.push_back(static_cast<uint64_t>(std::trunc(*v)));
            }
            if (nums.empty()) return std::nullopt;
            uint64_t acc = nums[0];
            for (size_t i = 1; i < nums.size(); ++i) {
                if (fn == "GCD") {
                    acc = std::gcd(acc, nums[i]);
                } else {
                    if (acc == 0 || nums[i] == 0) {
                        acc = 0;
                    } else {
                        acc = std::lcm(acc, nums[i]);
                    }
                }
            }
            return static_cast<double>(acc);
        }

        if (fn == "SIGN" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            if (*x > 1e-15) return 1.0;
            if (*x < -1e-15) return -1.0;
            return 0.0;
        }

        if ((fn == "EVEN" || fn == "ODD") && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            if (*x == 0.0) return (fn == "EVEN") ? 0.0 : 1.0;
            const double mag = std::ceil(std::abs(*x) - 1e-12);
            int64_t n = static_cast<int64_t>(mag);
            if (fn == "EVEN") {
                if ((n % 2) != 0) ++n;
            } else {
                if ((n % 2) == 0) ++n;
            }
            return (*x < 0.0) ? -static_cast<double>(n) : static_cast<double>(n);
        }

        if (fn == "INT" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            return std::floor(*x + 1e-12);
        }

        if (fn == "TRUNC" && (args.size() == 1 || args.size() == 2)) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            const double dig = (args.size() == 2)
                ? resolve_scalar_number(args[1], default_store, resolver).value_or(0.0)
                : 0.0;
            if (!x.has_value()) return std::nullopt;
            const double scale = std::pow(10.0, std::trunc(dig));
            if (!std::isfinite(scale) || scale == 0.0) return std::nullopt;
            return std::trunc((*x) * scale) / scale;
        }

        if (fn == "MROUND" && args.size() == 2) {
            const auto num = resolve_scalar_number(args[0], default_store, resolver);
            const auto mul = resolve_scalar_number(args[1], default_store, resolver);
            if (!num.has_value() || !mul.has_value() || std::abs(*mul) < 1e-15) return std::nullopt;
            if (((*num) > 0.0 && (*mul) < 0.0) || ((*num) < 0.0 && (*mul) > 0.0)) return std::nullopt;
            return std::round((*num) / (*mul)) * (*mul);
        }

        if ((fn == "ISODD" || fn == "ISEVEN") && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            if (!x.has_value()) return std::nullopt;
            const int64_t n = static_cast<int64_t>(std::trunc(*x));
            const bool is_odd = ((std::abs(n) % 2) != 0);
            if (fn == "ISODD") return is_odd ? 1.0 : 0.0;
            return is_odd ? 0.0 : 1.0;
        }

        if (fn == "ISBLANK" && args.size() == 1) {
            std::string_view tok = trim(args[0]);
            std::string_view sheet_part;
            std::string_view coord_part = tok;
            if (const size_t bang = tok.find('!'); bang != std::string_view::npos) {
                sheet_part = trim_quotes(trim(tok.substr(0, bang)));
                coord_part = trim(tok.substr(bang + 1));
            }
            const auto coord = parse_coord(coord_part);
            if (!coord.has_value()) return tok.empty() ? 1.0 : 0.0;
            const ColumnStore* st = sheet_part.empty()
                ? &default_store
                : (resolver ? resolver(sheet_part) : nullptr);
            if (st == nullptr) return 1.0;
            const auto cell = st->get_cell(coord->col, coord->row);
            const bool blank = std::holds_alternative<std::monostate>(cell) ||
                (std::holds_alternative<std::string>(cell) && std::get<std::string>(cell).empty());
            return blank ? 1.0 : 0.0;
        }

        if (fn == "ISNUMBER" && args.size() == 1) {
            const auto x = resolve_scalar_number(args[0], default_store, resolver);
            return x.has_value() ? 1.0 : 0.0;
        }

        if ((fn == "ISTEXT" || fn == "ISNONTEXT" || fn == "N") && args.size() == 1) {
            std::string_view tok = trim(args[0]);
            bool is_text = false;
            std::optional<double> num_val;
            std::string text_val;

            if (tok.size() >= 2 && tok.front() == '"' && tok.back() == '"') {
                is_text = true;
                text_val = std::string(tok.substr(1, tok.size() - 2));
            } else {
                std::string_view sheet_part;
                std::string_view coord_part = tok;
                if (const size_t bang = tok.find('!'); bang != std::string_view::npos) {
                    sheet_part = trim_quotes(trim(tok.substr(0, bang)));
                    coord_part = trim(tok.substr(bang + 1));
                }
                if (const auto coord = parse_coord(coord_part); coord.has_value()) {
                    const ColumnStore* st = sheet_part.empty()
                        ? &default_store
                        : (resolver ? resolver(sheet_part) : nullptr);
                    if (st != nullptr) {
                        const auto cell = st->get_cell(coord->col, coord->row);
                        if (std::holds_alternative<double>(cell)) {
                            num_val = std::get<double>(cell);
                        } else if (std::holds_alternative<std::string>(cell)) {
                            text_val = std::get<std::string>(cell);
                            is_text = !text_val.empty();
                        }
                    }
                } else {
                    num_val = resolve_scalar_number(tok, default_store, resolver);
                }
            }

            if (fn == "ISTEXT") return is_text ? 1.0 : 0.0;
            if (fn == "ISNONTEXT") return is_text ? 0.0 : 1.0;

            // =N(value)
            if (num_val.has_value()) return *num_val;
            const std::string up = to_upper(trim(text_val));
            if (up == "TRUE") return 1.0;
            return 0.0;
        }

        if (fn == "RAND" && (args.empty() || (args.size() == 1 && trim(args[0]).empty()))) {
            thread_local std::mt19937_64 rng(std::random_device{}());
            std::uniform_real_distribution<double> dist(0.0, 1.0);
            return dist(rng);
        }

        if (fn == "RANDBETWEEN" && args.size() == 2) {
            const auto lo_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto hi_opt = resolve_scalar_number(args[1], default_store, resolver);
            if (!lo_opt.has_value() || !hi_opt.has_value()) return std::nullopt;
            const int64_t lo = static_cast<int64_t>(std::ceil(*lo_opt));
            const int64_t hi = static_cast<int64_t>(std::floor(*hi_opt));
            if (lo > hi) return std::nullopt;
            thread_local std::mt19937_64 rng(std::random_device{}());
            std::uniform_int_distribution<int64_t> dist(lo, hi);
            return static_cast<double>(dist(rng));
        }

        if (fn == "QUOTIENT" && args.size() == 2) {
            const auto num = resolve_scalar_number(args[0], default_store, resolver);
            const auto den = resolve_scalar_number(args[1], default_store, resolver);
            if (!num.has_value() || !den.has_value() || std::abs(*den) < 1e-15) return std::nullopt;
            return std::trunc((*num) / (*den));
        }

        if ((fn == "BITAND" || fn == "BITOR" || fn == "BITXOR" || fn == "BITLSHIFT" || fn == "BITRSHIFT") && args.size() == 2) {
            const auto a_opt = resolve_scalar_number(args[0], default_store, resolver);
            const auto b_opt = resolve_scalar_number(args[1], default_store, resolver);
            if (!a_opt.has_value() || !b_opt.has_value()) return std::nullopt;

            constexpr uint64_t kMax48 = 281474976710655ULL;
            if (*a_opt < 0.0 || *a_opt > static_cast<double>(kMax48)) return std::nullopt;
            const uint64_t a = static_cast<uint64_t>(std::trunc(*a_opt));

            if (fn == "BITLSHIFT" || fn == "BITRSHIFT") {
                const int shift = static_cast<int>(std::trunc(*b_opt));
                if (shift < -53 || shift > 53) return std::nullopt;
                const bool left = (fn == "BITLSHIFT") ? (shift >= 0) : (shift < 0);
                const unsigned int mag = static_cast<unsigned int>(std::abs(shift));
                const uint64_t res = left ? (a << mag) : (a >> mag);
                if (res > kMax48) return std::nullopt;
                return static_cast<double>(res);
            }

            if (*b_opt < 0.0 || *b_opt > static_cast<double>(kMax48)) return std::nullopt;
            const uint64_t b = static_cast<uint64_t>(std::trunc(*b_opt));
            if (fn == "BITAND") return static_cast<double>(a & b);
            if (fn == "BITOR")  return static_cast<double>(a | b);
            return static_cast<double>(a ^ b);
        }

        return std::nullopt;
    }

private:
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
