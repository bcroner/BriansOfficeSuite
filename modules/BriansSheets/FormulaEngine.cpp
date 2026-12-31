#include "FormulaEngine.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <limits>
#include <numeric>
#include <queue>
#include <random>

namespace bos::sheets {

namespace {

using Kind = FormulaValue::Kind;
using Values = std::vector<FormulaValue>;
using Arrays = std::vector<FormulaArray>;

constexpr double kPi = 3.14159265358979323846;

bool is_alpha(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }
bool is_digit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
bool is_space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
// Bytes >= 0x80 belong to UTF-8 letters
bool is_name_char(char c) { return is_alpha(c) || is_digit(c) || c == '_' || c == '.' || (static_cast<unsigned char>(c) & 0x80U) != 0; }

std::string upper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
    while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
    return s;
}

std::optional<double> parse_number(std::string_view raw) {
    const std::string s(trim(raw));
    if (s.empty() || !(is_digit(s[0]) || s[0] == '-' || s[0] == '+' || s[0] == '.')) return std::nullopt;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || !std::isfinite(v) || s.find_first_of("xX") != std::string::npos) return std::nullopt;
    if (*end == '%' && end[1] == '\0') return v / 100.0;
    if (*end != '\0') return std::nullopt;
    return v;
}

const std::pair<const char*, FormulaErr> kErrorNames[] = {
    {"#DIV/0!", FormulaErr::DivZero}, {"#VALUE!", FormulaErr::Value}, {"#REF!", FormulaErr::Ref},
    {"#NAME?", FormulaErr::Name}, {"#NUM!", FormulaErr::Num}, {"#N/A", FormulaErr::NotAvailable},
    {"#CYCLE!", FormulaErr::Cycle}, {"#SPILL!", FormulaErr::Spill}, {"#ERROR!", FormulaErr::Parse}};

FormulaValue number_or_error(double v) {
    return std::isfinite(v) ? FormulaValue(v) : FormulaValue(FormulaErr::Num);
}

// ---------------------------------------------------------------- Coercion

FormulaValue to_number(const FormulaValue& v) {
    switch (v.kind) {
        case Kind::Number: return v;
        case Kind::Blank: return 0.0;
        case Kind::Bool: return v.num;
        case Kind::Error: return v;
        case Kind::Text: break;
    }
    if (const auto n = parse_number(v.text)) return *n;
    if (const auto d = FormulaEngine::parse_date(v.text)) return *d;
    return FormulaErr::Value;
}

FormulaValue to_bool(const FormulaValue& v) {
    switch (v.kind) {
        case Kind::Bool: case Kind::Error: return v;
        case Kind::Number: return FormulaValue::boolean(v.num != 0.0);
        case Kind::Blank: return FormulaValue::boolean(false);
        case Kind::Text: break;
    }
    const std::string u = upper(trim(v.text));
    if (u == "TRUE") return FormulaValue::boolean(true);
    if (u == "FALSE") return FormulaValue::boolean(false);
    return FormulaErr::Value;
}

bool numbers_equal(double a, double b) {
    return a == b || std::abs(a - b) <= 1e-14 * std::max(std::abs(a), std::abs(b));
}

// Spreadsheet order: numbers < text < FALSE < TRUE; text ignores case
int compare_values(const FormulaValue& a, const FormulaValue& b) {
    const auto rank = [](const FormulaValue& v) { return v.kind == Kind::Bool ? 2 : v.kind == Kind::Text ? 1 : 0; };
    if (a.is_blank() && b.kind == Kind::Text) return b.text.empty() ? 0 : -1;
    if (b.is_blank() && a.kind == Kind::Text) return a.text.empty() ? 0 : 1;
    if (a.is_blank() && b.kind == Kind::Bool) return b.num != 0.0 ? -1 : 0;
    if (b.is_blank() && a.kind == Kind::Bool) return a.num != 0.0 ? 1 : 0;
    if (rank(a) != rank(b)) return rank(a) < rank(b) ? -1 : 1;
    if (rank(a) == 1) {
        const std::string x = lower(a.text), y = lower(b.text);
        return x == y ? 0 : (x < y ? -1 : 1);
    }
    return numbers_equal(a.num, b.num) ? 0 : (a.num < b.num ? -1 : 1);
}

// * = any run, ? = any character, ~ escapes the next one. Both sides lower-cased.
bool wildcard_match(std::string_view pat, std::string_view txt) {
    size_t p = 0, t = 0, star = std::string_view::npos, mark = 0;
    while (t < txt.size()) {
        if (p < pat.size() && pat[p] == '~' && p + 1 < pat.size() && pat[p + 1] == txt[t]) { p += 2; ++t; }
        else if (p < pat.size() && pat[p] == '*') { star = p++; mark = t; }
        else if (p < pat.size() && pat[p] != '~' && (pat[p] == '?' || pat[p] == txt[t])) { ++p; ++t; }
        else if (star != std::string_view::npos) { p = star + 1; t = ++mark; }
        else return false;
    }
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

// A SUMIF-style criterion such as ">=10", "<>done", "Fal*" or 42
class Criterion {
public:
    explicit Criterion(const FormulaValue& v) {
        if (v.kind != Kind::Text) { rhs_ = v.is_blank() ? FormulaValue(0.0) : v; return; }
        std::string_view s = v.text;
        for (const char* op : {">=", "<=", "<>", ">", "<", "="}) {
            if (s.starts_with(op)) { op_ = op; s.remove_prefix(op_.size()); break; }
        }
        if (const auto n = parse_number(s)) rhs_ = *n;
        else rhs_ = FormulaValue::from_cell(std::string(s));
    }

    [[nodiscard]] bool matches(const FormulaValue& cell) const {
        if (op_ == "<>") return !equals(cell);
        if (op_ == "=") return equals(cell);
        if (cell.is_blank() || cell.is_error()) return false;
        const bool same_kind = cell.kind == rhs_.kind;
        if (!same_kind) {
            // Dates are text cells: compare them with date text by value
            return false;
        }
        const int c = compare_values(cell, rhs_);
        return op_ == ">" ? c > 0 : op_ == ">=" ? c >= 0 : op_ == "<" ? c < 0 : c <= 0;
    }

private:
    [[nodiscard]] bool equals(const FormulaValue& cell) const {
        if (rhs_.kind == Kind::Text) {
            if (rhs_.text.empty()) return cell.is_blank() || (cell.kind == Kind::Text && cell.text.empty());
            return cell.kind == Kind::Text && wildcard_match(lower(rhs_.text), lower(cell.text));
        }
        if (cell.kind == Kind::Text && rhs_.is_number()) {
            const auto n = parse_number(cell.text);
            return n && numbers_equal(*n, rhs_.num);
        }
        if (cell.is_error() && rhs_.is_error()) return cell.err == rhs_.err;
        return cell.kind == rhs_.kind && compare_values(cell, rhs_) == 0;
    }

    std::string op_{"="};
    FormulaValue rhs_;
};

// ---------------------------------------------------------------- Dates

struct DateParts { int y; unsigned m; unsigned d; double fraction; };

DateParts date_parts(double serial) {
    using namespace std::chrono;
    const double day = std::floor(serial);
    const sys_days base = sys_days{year{1899} / 12 / 30};
    const year_month_day ymd{base + days{static_cast<int>(day)}};
    return {static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()), serial - day};
}

double date_serial(int y, int m, int d) {
    using namespace std::chrono;
    const year_month ym = year{y} / January + months{m - 1};
    const sys_days sd = sys_days{ym / day{1}} + days{d - 1};
    return static_cast<double>((sd - sys_days{year{1899} / 12 / 30}).count());
}

double local_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return date_serial(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday) +
           (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec) / 86400.0;
}

bool is_date_text(const FormulaValue& v) { return v.kind == Kind::Text && FormulaEngine::parse_date(v.text).has_value(); }

// ---------------------------------------------------------------- Parser

struct RefToken { uint32_t col; size_t row; size_t len; bool abs_col; bool abs_row; };

// Reads [$]AB[$]12 at the start of s
std::optional<RefToken> read_ref(std::string_view s) {
    size_t i = 0;
    RefToken out{};
    if (i < s.size() && s[i] == '$') { out.abs_col = true; ++i; }
    uint64_t col = 0;
    const size_t letters = i;
    while (i < s.size() && is_alpha(s[i]) && i - letters < 4) col = col * 26 + static_cast<uint64_t>(std::toupper(static_cast<unsigned char>(s[i++])) - 'A' + 1);
    if (i == letters || col > kMaxSheetCols) return std::nullopt;
    if (i < s.size() && s[i] == '$') { out.abs_row = true; ++i; }
    uint64_t row = 0;
    const size_t digits = i;
    while (i < s.size() && is_digit(s[i]) && i - digits < 8) row = row * 10 + static_cast<uint64_t>(s[i++] - '0');
    if (i == digits || row == 0 || row > kMaxSheetRows) return std::nullopt;
    if (i < s.size() && (is_name_char(s[i]) || s[i] == '$')) return std::nullopt;
    out.col = static_cast<uint32_t>(col - 1);
    out.row = static_cast<size_t>(row - 1);
    out.len = i;
    return out;
}

// Reads a whole-column part such as $B
std::optional<std::pair<uint32_t, size_t>> read_column(std::string_view s) {
    size_t i = (!s.empty() && s[0] == '$') ? 1 : 0;
    const size_t start = i;
    uint64_t col = 0;
    while (i < s.size() && is_alpha(s[i]) && i - start < 4) col = col * 26 + static_cast<uint64_t>(std::toupper(static_cast<unsigned char>(s[i++])) - 'A' + 1);
    if (i == start || col > kMaxSheetCols || (i < s.size() && (is_name_char(s[i]) || s[i] == '$'))) return std::nullopt;
    return std::make_pair(static_cast<uint32_t>(col - 1), i);
}

class Parser {
public:
    explicit Parser(std::string_view s) : s_(s) {}

    FormulaNodePtr run() {
        auto n = comparison();
        skip();
        return (ok_ && n && i_ == s_.size()) ? n : nullptr;
    }

private:
    void skip() { while (i_ < s_.size() && is_space(s_[i_])) ++i_; }
    bool eat(std::string_view tok) {
        skip();
        if (!s_.substr(i_).starts_with(tok)) return false;
        i_ += tok.size();
        return true;
    }
    FormulaNodePtr fail() { ok_ = false; return nullptr; }

    FormulaNodePtr make(FormulaNode::Type t, std::string name, std::vector<FormulaNodePtr> args) {
        auto n = std::make_shared<FormulaNode>();
        for (const auto& a : args) n->height = std::max(n->height, a->height + 1);
        if (n->height > 1000) return fail(); // Long chains (1+1+1+...) are deep without being nested
        n->type = t;
        n->name = std::move(name);
        n->args = std::move(args);
        return n;
    }
    static FormulaNodePtr literal(FormulaValue v) {
        auto n = std::make_shared<FormulaNode>();
        n->literal = std::move(v);
        return n;
    }

    template <typename Next>
    FormulaNodePtr chain(std::initializer_list<const char*> ops, Next next) {
        auto lhs = next();
        while (ok_) {
            const char* found = nullptr;
            for (const char* op : ops) {
                if (eat(op)) { found = op; break; }
            }
            if (!found) return lhs;
            auto rhs = next();
            if (!ok_) return nullptr;
            lhs = make(FormulaNode::Type::Binary, found, {lhs, rhs});
        }
        return nullptr;
    }

    FormulaNodePtr comparison() {
        return chain({"<=", ">=", "<>", "=", "<", ">"}, [this] { return concat(); });
    }
    FormulaNodePtr concat() { return chain({"&"}, [this] { return sum(); }); }
    FormulaNodePtr sum() { return chain({"+", "-"}, [this] { return product(); }); }
    FormulaNodePtr product() { return chain({"*", "/"}, [this] { return power(); }); }
    FormulaNodePtr power() { return chain({"^"}, [this] { return unary(); }); }

    FormulaNodePtr unary() {
        if (++depth_ > 200) return fail();
        FormulaNodePtr out;
        if (eat("-")) out = wrap("-");
        else if (eat("+")) out = wrap("+");
        else out = postfix();
        --depth_;
        return out;
    }
    FormulaNodePtr wrap(const char* op) {
        auto inner = unary();
        return ok_ ? make(FormulaNode::Type::Unary, op, {inner}) : nullptr;
    }
    FormulaNodePtr postfix() {
        auto n = primary();
        while (ok_ && eat("%")) n = make(FormulaNode::Type::Percent, "%", {n});
        return n;
    }

    FormulaNodePtr primary() {
        skip();
        if (i_ >= s_.size()) return fail();
        const char c = s_[i_];
        if (c == '(') {
            ++i_;
            auto n = comparison();
            return ok_ && eat(")") ? n : fail();
        }
        if (c == '"') return string_literal();
        if (c == '#') {
            for (const auto& [name, err] : kErrorNames) {
                if (upper(s_.substr(i_, std::char_traits<char>::length(name))) == name) { i_ += std::char_traits<char>::length(name); return literal(err); }
            }
            return fail();
        }
        if (is_digit(c) || c == '.') {
            const std::string rest(s_.substr(i_, 64));
            char* end = nullptr;
            const double v = std::strtod(rest.c_str(), &end);
            if (end == rest.c_str() || !std::isfinite(v)) return fail();
            i_ += static_cast<size_t>(end - rest.c_str());
            if (i_ < s_.size() && is_name_char(s_[i_])) return fail();
            return literal(v);
        }
        if (c == '\'') {
            std::string sheet;
            size_t j = i_ + 1;
            for (;; ++j) {
                if (j >= s_.size()) return fail();
                if (s_[j] == '\'') {
                    if (j + 1 < s_.size() && s_[j + 1] == '\'') ++j;
                    else break;
                }
                sheet.push_back(s_[j]);
            }
            if (j + 1 >= s_.size() || s_[j + 1] != '!') return fail();
            i_ = j + 2;
            return range(std::move(sheet));
        }
        if (c == '$') return range({});
        if (is_name_char(c)) return name();
        return fail();
    }

    FormulaNodePtr string_literal() {
        std::string out;
        for (++i_; i_ < s_.size(); ++i_) {
            if (s_[i_] == '"') {
                if (i_ + 1 < s_.size() && s_[i_ + 1] == '"') ++i_;
                else { ++i_; return literal(std::move(out)); }
            }
            out.push_back(s_[i_]);
        }
        return fail();
    }

    FormulaNodePtr range(std::string sheet) {
        const std::string_view rest = s_.substr(i_);
        auto node = std::make_shared<FormulaNode>();
        node->type = FormulaNode::Type::Range;
        FormulaRange& r = node->range;
        r.sheet = std::move(sheet);
        if (const auto a = read_ref(rest)) {
            i_ += a->len;
            r.c0 = r.c1 = a->col;
            r.r0 = r.r1 = a->row;
            const size_t save = i_;
            if (eat(":")) {
                skip();
                const auto b = read_ref(s_.substr(i_));
                if (!b) { i_ = save; return fail(); }
                i_ += b->len;
                r.single = false;
                r.c1 = std::max(a->col, b->col);
                r.c0 = std::min(a->col, b->col);
                r.r1 = std::max(a->row, b->row);
                r.r0 = std::min(a->row, b->row);
            }
            return node;
        }
        if (const auto a = read_column(rest); a && rest.substr(a->second).starts_with(":")) {
            const auto b = read_column(rest.substr(a->second + 1));
            if (!b) return fail();
            i_ += a->second + 1 + b->second;
            r.single = false;
            r.c0 = std::min(a->first, b->first);
            r.c1 = std::max(a->first, b->first);
            r.r0 = 0;
            r.r1 = kMaxSheetRows - 1;
            return node;
        }
        return fail();
    }

    FormulaNodePtr name() {
        size_t j = i_;
        while (j < s_.size() && is_name_char(s_[j])) ++j;
        const std::string_view word = s_.substr(i_, j - i_);
        if (j < s_.size() && s_[j] == '!') {
            i_ = j + 1;
            return range(std::string(word));
        }
        size_t k = j;
        while (k < s_.size() && is_space(s_[k])) ++k;
        if (k < s_.size() && s_[k] == '(') {
            i_ = k + 1;
            return call(upper(word));
        }
        const std::string_view rest = s_.substr(i_);
        if (read_ref(rest) || (read_column(rest) && j < s_.size() && s_[j] == ':') || (j < s_.size() && s_[j] == '$')) return range({});
        i_ = j;
        const std::string u = upper(word);
        if (u == "TRUE" || u == "FALSE") return literal(FormulaValue::boolean(u == "TRUE"));
        return literal(FormulaErr::Name);
    }

    FormulaNodePtr call(std::string fn) {
        std::vector<FormulaNodePtr> args;
        if (!eat(")")) {
            while (true) {
                skip();
                if (i_ < s_.size() && (s_[i_] == ',' || s_[i_] == ')')) args.push_back(literal(FormulaValue{})); // Omitted argument
                else args.push_back(comparison());
                if (!ok_) return nullptr;
                if (eat(")")) break;
                if (!eat(",")) return fail();
            }
        }
        return make(FormulaNode::Type::Call, std::move(fn), std::move(args));
    }

    std::string_view s_;
    size_t i_{0};
    int depth_{0};
    bool ok_{true};
};

// ---------------------------------------------------------------- Function library

// Numbers of an argument list. Text inside ranges is skipped; text typed as an
// argument must be numeric. The first error found is returned in `error`.
struct Numbers {
    std::vector<double> v;
    std::optional<FormulaErr> error;
};

Numbers gather(const Arrays& args, size_t from = 0, size_t to = SIZE_MAX) {
    Numbers out;
    for (size_t i = from; i < std::min(to, args.size()); ++i) {
        for (const auto& cell : args[i].cells) {
            if (cell.is_error()) { out.error = cell.err; return out; }
            if (cell.is_number()) out.v.push_back(cell.num);
            else if (args[i].from_range) {
                continue;
            } else if (!cell.is_blank()) {
                const auto n = to_number(cell);
                if (n.is_error()) { out.error = n.err; return out; }
                out.v.push_back(n.num);
            }
        }
    }
    return out;
}

// (y, x) pairs where both ranges hold a number
std::optional<FormulaErr> gather_pairs(const FormulaArray& a, const FormulaArray& b, std::vector<double>& y, std::vector<double>& x) {
    if (a.cells.size() != b.cells.size()) return FormulaErr::NotAvailable;
    for (size_t i = 0; i < a.cells.size(); ++i) {
        if (a.cells[i].is_error()) return a.cells[i].err;
        if (b.cells[i].is_error()) return b.cells[i].err;
        if (a.cells[i].is_number() && b.cells[i].is_number()) { y.push_back(a.cells[i].num); x.push_back(b.cells[i].num); }
    }
    return std::nullopt;
}

double mean_of(const std::vector<double>& v) { return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size()); }

double sq_dev(const std::vector<double>& v) {
    const double m = mean_of(v);
    double s = 0.0;
    for (double x : v) s += (x - m) * (x - m);
    return s;
}

double round_to(double x, double digits) {
    const double p = std::pow(10.0, std::trunc(std::abs(digits)));
    const double scaled = digits >= 0 ? x * p : x / p;
    // 2.675 * 100 is 267.49999999999997; nudge so that decimal halves round away from zero
    const double r = std::round(scaled + std::copysign(std::abs(scaled) * 1e-15, scaled));
    return digits >= 0 ? r / p : r * p;
}

size_t utf8_len(std::string_view s) {
    return static_cast<size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

// Byte offset of the n-th (0-based) character
size_t utf8_pos(std::string_view s, size_t n) {
    size_t i = 0;
    while (i < s.size() && n > 0) {
        ++i;
        while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0U) == 0x80U) ++i;
        --n;
    }
    return i;
}

std::string format_text(double v, const std::string& fmt) {
    static const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    const std::string low = lower(fmt);
    if (low == "general" || low == "@") return FormulaValue(v).to_text();
    if (low.find_first_of("ymdhs") != std::string::npos && low.find_first_of("0#") == std::string::npos) {
        const DateParts p = date_parts(v);
        const int secs = static_cast<int>(std::lround(p.fraction * 86400.0)) % 86400;
        const bool ampm = low.find("am/pm") != std::string::npos;
        std::string out;
        char buf[16];
        char last = 0;
        for (size_t i = 0; i < low.size();) {
            const char c = low[i];
            if (ampm && low.substr(i, 5) == "am/pm") { out += secs >= 43200 ? "PM" : "AM"; i += 5; continue; }
            size_t n = 1;
            while (i + n < low.size() && low[i + n] == c) ++n;
            const auto put = [&](int value) { std::snprintf(buf, sizeof(buf), n >= 2 ? "%02d" : "%d", value); out += buf; };
            if (c == 'y') { if (n > 2) out += std::to_string(p.y); else { std::snprintf(buf, sizeof(buf), "%02d", p.y % 100); out += buf; } }
            else if (c == 'm' && (last == 'h' || low.substr(i + n, 2).find('s') != std::string::npos)) put(secs / 60 % 60);
            else if (c == 'm') { const std::string m = kMonths[p.m - 1]; if (n >= 4) out += m; else if (n == 3) out += m.substr(0, 3); else put(static_cast<int>(p.m)); }
            else if (c == 'd') { const std::string d = kDays[(static_cast<int64_t>(std::floor(v)) + 6) % 7]; if (n >= 4) out += d; else if (n == 3) out += d.substr(0, 3); else put(static_cast<int>(p.d)); }
            else if (c == 'h') { int h = secs / 3600; if (ampm) h = h % 12 == 0 ? 12 : h % 12; put(h); }
            else if (c == 's') put(secs % 60);
            else { out += fmt.substr(i, n); i += n; continue; }
            last = c;
            i += n;
        }
        return out;
    }
    const size_t first = fmt.find_first_of("0#");
    if (first == std::string::npos) return fmt;
    const size_t last = fmt.find_last_of("0#");
    std::string prefix = fmt.substr(0, first), suffix = fmt.substr(last + 1);
    const std::string core = fmt.substr(first, last - first + 1);
    if (suffix.find('%') != std::string::npos) v *= 100.0;
    const auto unquote = [](std::string& s) { std::erase(s, '"'); };
    unquote(prefix);
    unquote(suffix);
    const size_t exp = core.find_first_of("eE");
    const std::string mant = core.substr(0, exp);
    const size_t dot = mant.find('.');
    const int decimals = dot == std::string::npos ? 0 : static_cast<int>(mant.size() - dot - 1);
    const int required = dot == std::string::npos ? 0 : static_cast<int>(std::count(mant.begin() + static_cast<ptrdiff_t>(dot), mant.end(), '0'));
    char buf[512];
    if (exp != std::string::npos) {
        std::snprintf(buf, sizeof(buf), "%.*E", decimals, v);
        return prefix + buf + suffix;
    }
    const double rounded = round_to(v, decimals);
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, std::abs(rounded));
    std::string body = buf;
    if (decimals > required) {
        size_t keep = body.size() - static_cast<size_t>(decimals - required);
        while (body.size() > keep && body.back() == '0') body.pop_back();
        if (body.back() == '.') body.pop_back();
    }
    size_t int_len = std::min(body.find('.'), body.size());
    const size_t min_int = static_cast<size_t>(std::count(mant.begin(), mant.begin() + static_cast<ptrdiff_t>(std::min(dot, mant.size())), '0'));
    if (int_len < min_int) { body.insert(0, min_int - int_len, '0'); int_len = min_int; }
    if (mant.find(',') != std::string::npos) {
        for (size_t i = int_len; i > 3; i -= 3) body.insert(i - 3, ",");
    }
    return (rounded < 0 ? "-" : "") + prefix + body + suffix;
}

std::string roman(int n) {
    static constexpr int kVals[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
    static constexpr const char* kSyms[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
    std::string out;
    for (size_t i = 0; i < 13; ++i) {
        for (; n >= kVals[i]; n -= kVals[i]) out += kSyms[i];
    }
    return out;
}

FormulaValue arabic(std::string_view s) {
    s = trim(s);
    const bool neg = s.starts_with('-');
    if (neg) s.remove_prefix(1);
    int total = 0, prev = 0;
    for (size_t i = s.size(); i > 0; --i) {
        int v = 0;
        switch (std::toupper(static_cast<unsigned char>(s[i - 1]))) {
            case 'I': v = 1; break; case 'V': v = 5; break; case 'X': v = 10; break; case 'L': v = 50; break;
            case 'C': v = 100; break; case 'D': v = 500; break; case 'M': v = 1000; break;
            default: return FormulaErr::Value;
        }
        total += v < prev ? -v : v;
        prev = std::max(prev, v);
    }
    return static_cast<double>(neg ? -total : total);
}

double annuity(double rate, double nper, double pmt, double pv, double fv, double type) {
    if (std::abs(rate) < 1e-12) return pv + pmt * nper + fv;
    const double f = std::pow(1.0 + rate, nper);
    return pv * f + pmt * (1.0 + rate * type) * (f - 1.0) / rate + fv;
}

// Root of f by Newton from `guess`, then by bracketing if Newton wanders off
FormulaValue solve_rate(const std::function<double(double)>& f, double guess) {
    double r = guess > -0.99 ? guess : 0.1;
    for (int i = 0; i < 60; ++i) {
        const double h = 1e-7 * std::max(1.0, std::abs(r));
        const double fr = f(r);
        const double slope = (f(r + h) - f(r - h)) / (2.0 * h);
        if (!std::isfinite(fr) || !std::isfinite(slope) || slope == 0.0) break;
        const double next = r - fr / slope;
        if (next <= -1.0 || !std::isfinite(next)) break;
        if (std::abs(next - r) < 1e-13 * std::max(1.0, std::abs(r))) return next;
        r = next;
    }
    double lo = -0.999999, flo = f(lo);
    for (double hi : {-0.9, -0.5, -0.1, 0.0, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 100.0, 1000.0}) {
        const double fhi = f(hi);
        if (std::isfinite(flo) && std::isfinite(fhi) && (flo < 0) != (fhi < 0)) {
            double a = lo, b = hi;
            for (int i = 0; i < 200; ++i) {
                const double m = 0.5 * (a + b);
                if ((f(m) < 0) == (flo < 0)) a = m; else b = m;
            }
            return 0.5 * (a + b);
        }
        lo = hi;
        flo = fhi;
    }
    return FormulaErr::Num;
}

std::mt19937_64& rng() {
    static std::mt19937_64 gen{std::random_device{}()};
    return gen;
}

// Functions of single values. A range given to one of these is mapped cell by cell.
struct ScalarFn {
    size_t min_args;
    size_t max_args;
    std::function<FormulaValue(const Values&)> fn;
    bool sees_errors{false}; // Gets error arguments instead of passing them straight on
};

using NumFn = std::function<FormulaValue(const std::vector<double>&)>;

ScalarFn numeric(size_t lo, size_t hi, NumFn fn) {
    return {lo, hi, [fn = std::move(fn)](const Values& a) -> FormulaValue {
        std::vector<double> n;
        for (const auto& v : a) {
            const auto c = to_number(v);
            if (c.is_error()) return c;
            n.push_back(c.num);
        }
        const FormulaValue r = fn(n);
        return r.is_number() ? number_or_error(r.num) : r;
    }};
}

const std::unordered_map<std::string, ScalarFn>& scalar_functions() {
    using N = const std::vector<double>&;
    using V = const Values&;
    using R = FormulaValue;
    static const std::unordered_map<std::string, ScalarFn> table = [] {
        std::unordered_map<std::string, ScalarFn> t;
        const auto num1 = [&t](const char* name, double (*f)(double)) { t[name] = numeric(1, 1, [f](N a) -> R { return f(a[0]); }); };
        num1("ABS", [](double x) { return std::abs(x); });
        num1("SQRT", [](double x) { return std::sqrt(x); });
        num1("SIN", [](double x) { return std::sin(x); });
        num1("COS", [](double x) { return std::cos(x); });
        num1("TAN", [](double x) { return std::tan(x); });
        num1("ASIN", [](double x) { return std::asin(x); });
        num1("ACOS", [](double x) { return std::acos(x); });
        num1("ATAN", [](double x) { return std::atan(x); });
        num1("SINH", [](double x) { return std::sinh(x); });
        num1("COSH", [](double x) { return std::cosh(x); });
        num1("TANH", [](double x) { return std::tanh(x); });
        num1("EXP", [](double x) { return std::exp(x); });
        num1("LN", [](double x) { return x > 0 ? std::log(x) : NAN; });
        num1("LOG10", [](double x) { return x > 0 ? std::log10(x) : NAN; });
        num1("DEGREES", [](double x) { return x * 180.0 / kPi; });
        num1("RADIANS", [](double x) { return x * kPi / 180.0; });
        num1("INT", [](double x) { return std::floor(x + std::abs(x) * 1e-15); });
        num1("SIGN", [](double x) { return x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0; });
        num1("EVEN", [](double x) { return std::copysign(std::ceil(std::abs(x) / 2.0 - 1e-12) * 2.0, x); });
        num1("ODD", [](double x) { return x == 0.0 ? 1.0 : std::copysign(std::max(1.0, std::ceil((std::abs(x) - 1.0) / 2.0 - 1e-12) * 2.0 + 1.0), x); });
        num1("FACT", [](double x) { return x < 0 || x > 170 ? NAN : std::round(std::tgamma(std::trunc(x) + 1.0)); });
        t["PI"] = numeric(0, 0, [](N) -> R { return kPi; });
        t["RAND"] = numeric(0, 0, [](N) -> R { return std::uniform_real_distribution<double>(0.0, 1.0)(rng()); });
        t["RANDBETWEEN"] = numeric(2, 2, [](N a) -> R {
            const double lo = std::ceil(a[0]), hi = std::floor(a[1]);
            if (lo > hi || std::abs(lo) > 9e15 || std::abs(hi) > 9e15) return FormulaErr::Num;
            return static_cast<double>(std::uniform_int_distribution<int64_t>(static_cast<int64_t>(lo), static_cast<int64_t>(hi))(rng()));
        });
        t["ATAN2"] = numeric(2, 2, [](N a) -> R { return a[0] == 0 && a[1] == 0 ? R(FormulaErr::DivZero) : R(std::atan2(a[1], a[0])); });
        t["POWER"] = numeric(2, 2, [](N a) -> R { return a[0] == 0 && a[1] < 0 ? R(FormulaErr::DivZero) : R(std::pow(a[0], a[1])); });
        t["MOD"] = numeric(2, 2, [](N a) -> R { return a[1] == 0 ? R(FormulaErr::DivZero) : R(a[0] - a[1] * std::floor(a[0] / a[1])); });
        t["QUOTIENT"] = numeric(2, 2, [](N a) -> R { return a[1] == 0 ? R(FormulaErr::DivZero) : R(std::trunc(a[0] / a[1])); });
        t["LOG"] = numeric(1, 2, [](N a) -> R {
            const double b = a.size() > 1 ? a[1] : 10.0;
            if (a[0] <= 0 || b <= 0) return FormulaErr::Num;
            if (b == 1.0) return FormulaErr::DivZero;
            return b == 10.0 ? std::log10(a[0]) : std::log(a[0]) / std::log(b);
        });
        t["ROUND"] = numeric(1, 2, [](N a) -> R { return round_to(a[0], a.size() > 1 ? a[1] : 0.0); });
        const auto directed = [](bool up) {
            return numeric(1, 2, [up](N a) -> R {
                const double d = a.size() > 1 ? std::trunc(a[1]) : 0.0;
                const double p = std::pow(10.0, d);
                const double s = std::abs(a[0]) * p;
                const double near = std::round(s);
                const double snapped = std::abs(s - near) <= 1e-9 * std::max(1.0, near) * 1e-3 ? near : s;
                return std::copysign((up ? std::ceil(snapped) : std::floor(snapped)) / p, a[0]);
            });
        };
        t["ROUNDUP"] = directed(true);
        t["ROUNDDOWN"] = directed(false);
        t["TRUNC"] = directed(false);
        const auto multiple = [](bool up) {
            return numeric(1, 2, [up](N a) -> R {
                const double sig = a.size() > 1 ? std::abs(a[1]) : 1.0;
                if (sig == 0) return up ? R(0.0) : R(FormulaErr::DivZero);
                const double q = a[0] / sig;
                return (up ? std::ceil(q - 1e-12) : std::floor(q + 1e-12)) * sig;
            });
        };
        t["CEILING"] = t["CEILING.MATH"] = multiple(true);
        t["FLOOR"] = t["FLOOR.MATH"] = multiple(false);
        t["MROUND"] = numeric(2, 2, [](N a) -> R {
            if (a[1] == 0) return 0.0;
            if (a[0] * a[1] < 0) return FormulaErr::Num;
            return std::round(a[0] / a[1] * (1.0 + 1e-15)) * a[1];
        });
        t["COMBIN"] = numeric(2, 2, [](N a) -> R {
            const double n = std::trunc(a[0]);
            double k = std::trunc(a[1]);
            if (n < 0 || k < 0 || k > n) return FormulaErr::Num;
            k = std::min(k, n - k);
            double r = 1.0;
            for (double i = 1; i <= k && std::isfinite(r); ++i) r = r * (n - k + i) / i;
            return std::round(r);
        });
        t["PERMUT"] = numeric(2, 2, [](N a) -> R {
            const double n = std::trunc(a[0]), k = std::trunc(a[1]);
            if (n < 0 || k < 0 || k > n) return FormulaErr::Num;
            double r = 1.0;
            for (double i = 0; i < k && std::isfinite(r); ++i) r *= n - i;
            return r;
        });
        const auto bits = [&t](const char* name, uint64_t (*f)(uint64_t, uint64_t)) {
            t[name] = numeric(2, 2, [f](N a) -> R {
                constexpr double kMax = 281474976710656.0; // 2^48, the limit spreadsheets use
                if (a[0] < 0 || a[1] < 0 || a[0] >= kMax || a[1] >= kMax || a[0] != std::trunc(a[0]) || a[1] != std::trunc(a[1])) return FormulaErr::Num;
                return static_cast<double>(f(static_cast<uint64_t>(a[0]), static_cast<uint64_t>(a[1])));
            });
        };
        bits("BITAND", [](uint64_t x, uint64_t y) { return x & y; });
        bits("BITOR", [](uint64_t x, uint64_t y) { return x | y; });
        bits("BITXOR", [](uint64_t x, uint64_t y) { return x ^ y; });
        const auto shift = [](double dir) {
            return numeric(2, 2, [dir](N a) -> R {
                const double by = std::trunc(a[1]) * dir;
                if (a[0] < 0 || a[0] >= 281474976710656.0 || std::abs(by) > 53) return FormulaErr::Num;
                const double r = std::floor(std::trunc(a[0]) * std::pow(2.0, by));
                return r >= 281474976710656.0 ? R(FormulaErr::Num) : R(r);
            });
        };
        t["BITLSHIFT"] = shift(1.0);
        t["BITRSHIFT"] = shift(-1.0);
        t["ISEVEN"] = numeric(1, 1, [](N a) -> R { return R::boolean(std::fmod(std::trunc(std::abs(a[0])), 2.0) == 0.0); });
        t["ISODD"] = numeric(1, 1, [](N a) -> R { return R::boolean(std::fmod(std::trunc(std::abs(a[0])), 2.0) == 1.0); });

        // Information
        const auto info = [&t](const char* name, bool (*f)(const FormulaValue&)) {
            t[name] = ScalarFn{1, 1, [f](V a) -> R { return R::boolean(f(a[0])); }, true};
        };
        info("ISBLANK", [](const FormulaValue& v) { return v.is_blank(); });
        info("ISNUMBER", [](const FormulaValue& v) { return v.is_number(); });
        info("ISTEXT", [](const FormulaValue& v) { return v.kind == Kind::Text; });
        info("ISNONTEXT", [](const FormulaValue& v) { return v.kind != Kind::Text; });
        info("ISLOGICAL", [](const FormulaValue& v) { return v.kind == Kind::Bool; });
        info("ISERROR", [](const FormulaValue& v) { return v.is_error(); });
        info("ISERR", [](const FormulaValue& v) { return v.is_error() && v.err != FormulaErr::NotAvailable; });
        info("ISNA", [](const FormulaValue& v) { return v.is_error() && v.err == FormulaErr::NotAvailable; });
        t["N"] = ScalarFn{1, 1, [](V a) -> R { return a[0].is_number() || a[0].kind == Kind::Bool ? R(a[0].num) : R(0.0); }};
        t["T"] = ScalarFn{1, 1, [](V a) -> R { return a[0].kind == Kind::Text ? a[0] : R(""); }};
        t["NA"] = ScalarFn{0, 0, [](V) -> R { return FormulaErr::NotAvailable; }};
        t["TRUE"] = ScalarFn{0, 0, [](V) -> R { return R::boolean(true); }};
        t["FALSE"] = ScalarFn{0, 0, [](V) -> R { return R::boolean(false); }};
        t["NOT"] = ScalarFn{1, 1, [](V a) -> R {
            const auto b = to_bool(a[0]);
            return b.is_error() ? b : R::boolean(b.num == 0.0);
        }};

        // Text
        t["LEN"] = ScalarFn{1, 1, [](V a) -> R { return static_cast<double>(utf8_len(a[0].to_text())); }};
        t["LEFT"] = ScalarFn{1, 2, [](V a) -> R {
            const std::string s = a[0].to_text();
            const auto n = a.size() > 1 ? to_number(a[1]) : R(1.0);
            if (n.is_error()) return n;
            if (n.num < 0) return FormulaErr::Value;
            return s.substr(0, utf8_pos(s, static_cast<size_t>(std::min(n.num, 1e9))));
        }};
        t["RIGHT"] = ScalarFn{1, 2, [](V a) -> R {
            const std::string s = a[0].to_text();
            const auto n = a.size() > 1 ? to_number(a[1]) : R(1.0);
            if (n.is_error()) return n;
            if (n.num < 0) return FormulaErr::Value;
            const size_t len = utf8_len(s), take = std::min(len, static_cast<size_t>(std::min(n.num, 1e9)));
            return s.substr(utf8_pos(s, len - take));
        }};
        t["MID"] = ScalarFn{3, 3, [](V a) -> R {
            const std::string s = a[0].to_text();
            const auto st = to_number(a[1]), n = to_number(a[2]);
            if (st.is_error()) return st;
            if (n.is_error()) return n;
            if (st.num < 1 || n.num < 0) return FormulaErr::Value;
            const size_t from = utf8_pos(s, static_cast<size_t>(std::min(st.num, 1e9)) - 1);
            const std::string rest = s.substr(from);
            return rest.substr(0, utf8_pos(rest, static_cast<size_t>(std::min(n.num, 1e9))));
        }};
        t["UPPER"] = ScalarFn{1, 1, [](V a) -> R { return upper(a[0].to_text()); }};
        t["LOWER"] = ScalarFn{1, 1, [](V a) -> R { return lower(a[0].to_text()); }};
        t["PROPER"] = ScalarFn{1, 1, [](V a) -> R {
            std::string s = lower(a[0].to_text());
            bool start = true;
            for (char& c : s) {
                if (start) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                start = !is_alpha(c) && (static_cast<unsigned char>(c) & 0x80U) == 0;
            }
            return s;
        }};
        t["TRIM"] = ScalarFn{1, 1, [](V a) -> R {
            std::string out;
            for (char c : a[0].to_text()) {
                if (is_space(c)) { if (!out.empty() && out.back() != ' ') out.push_back(' '); }
                else out.push_back(c);
            }
            if (!out.empty() && out.back() == ' ') out.pop_back();
            return out;
        }};
        t["EXACT"] = ScalarFn{2, 2, [](V a) -> R { return R::boolean(a[0].to_text() == a[1].to_text()); }};
        t["REPT"] = ScalarFn{2, 2, [](V a) -> R {
            const auto n = to_number(a[1]);
            if (n.is_error()) return n;
            const std::string unit = a[0].to_text();
            if (n.num < 0 || std::trunc(n.num) * static_cast<double>(unit.size()) > 32767.0) return FormulaErr::Value;
            std::string out;
            for (double i = 1; i <= n.num; ++i) out += unit;
            return out;
        }};
        t["SUBSTITUTE"] = ScalarFn{3, 4, [](V a) -> R {
            const std::string s = a[0].to_text(), from = a[1].to_text(), to = a[2].to_text();
            double only = 0;
            if (a.size() > 3) {
                const auto n = to_number(a[3]);
                if (n.is_error()) return n;
                if (n.num < 1) return FormulaErr::Value;
                only = std::trunc(n.num);
            }
            if (from.empty()) return s;
            std::string out;
            size_t pos = 0;
            for (double seen = 1;; ++seen) {
                const size_t hit = s.find(from, pos);
                if (hit == std::string::npos) break;
                out += s.substr(pos, hit - pos);
                out += (only == 0 || only == seen) ? to : from;
                pos = hit + from.size();
            }
            return out + s.substr(pos);
        }};
        t["REPLACE"] = ScalarFn{4, 4, [](V a) -> R {
            const std::string s = a[0].to_text();
            const auto st = to_number(a[1]), n = to_number(a[2]);
            if (st.is_error()) return st;
            if (n.is_error()) return n;
            if (st.num < 1 || n.num < 0) return FormulaErr::Value;
            const size_t from = utf8_pos(s, static_cast<size_t>(std::min(st.num, 1e9)) - 1);
            const std::string rest = s.substr(from);
            return s.substr(0, from) + a[3].to_text() + rest.substr(utf8_pos(rest, static_cast<size_t>(std::min(n.num, 1e9))));
        }};
        const auto finder = [](bool exact) {
            return ScalarFn{2, 3, [exact](V a) -> R {
                std::string needle = a[0].to_text(), hay = a[1].to_text();
                const auto st = a.size() > 2 ? to_number(a[2]) : R(1.0);
                if (st.is_error()) return st;
                if (st.num < 1 || st.num > static_cast<double>(utf8_len(hay)) + 1) return FormulaErr::Value;
                if (!exact) { needle = lower(needle); hay = lower(hay); }
                const size_t from = utf8_pos(hay, static_cast<size_t>(st.num) - 1);
                size_t hit = std::string::npos;
                if (!exact && needle.find_first_of("*?~") != std::string::npos) {
                    for (size_t i = from; i <= hay.size() && hit == std::string::npos; ++i) {
                        if (wildcard_match(needle + "*", std::string_view(hay).substr(i))) hit = i;
                    }
                } else {
                    hit = hay.find(needle, from);
                }
                if (hit == std::string::npos) return FormulaErr::Value;
                return static_cast<double>(utf8_len(std::string_view(hay).substr(0, hit)) + 1);
            }};
        };
        t["FIND"] = finder(true);
        t["SEARCH"] = finder(false);
        t["VALUE"] = ScalarFn{1, 1, [](V a) -> R {
            std::string s;
            for (char c : a[0].to_text()) if (c != ',' && c != '$') s.push_back(c);
            return to_number(a[0].kind == Kind::Text && !FormulaEngine::parse_date(a[0].text) ? R(s) : a[0]);
        }};
        t["TEXT"] = ScalarFn{2, 2, [](V a) -> R {
            const auto n = to_number(a[0]);
            return n.is_error() ? (a[0].kind == Kind::Text ? a[0] : n) : R(format_text(n.num, a[1].to_text()));
        }};
        t["CHAR"] = numeric(1, 1, [](N a) -> R {
            if (a[0] < 1 || a[0] >= 128) return FormulaErr::Value;
            return std::string(1, static_cast<char>(a[0]));
        });
        t["CODE"] = ScalarFn{1, 1, [](V a) -> R {
            const std::string s = a[0].to_text();
            return s.empty() ? R(FormulaErr::Value) : R(static_cast<double>(static_cast<unsigned char>(s[0])));
        }};
        t["ROMAN"] = numeric(1, 1, [](N a) -> R {
            return a[0] < 0 || a[0] >= 4000 ? R(FormulaErr::Value) : R(roman(static_cast<int>(a[0])));
        });
        t["ARABIC"] = ScalarFn{1, 1, [](V a) -> R { return arabic(a[0].to_text()); }};
        t["BASE"] = numeric(2, 3, [](N a) -> R {
            const double width = a.size() > 2 ? a[2] : 0;
            if (a[0] < 0 || a[0] > 9007199254740991.0 || a[1] < 2 || a[1] >= 37 || width < 0 || width > 255) return FormulaErr::Num;
            auto n = static_cast<uint64_t>(a[0]);
            const auto radix = static_cast<uint64_t>(a[1]);
            std::string out;
            do { out.insert(out.begin(), "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[n % radix]); n /= radix; } while (n != 0);
            if (out.size() < static_cast<size_t>(width)) out.insert(0, static_cast<size_t>(width) - out.size(), '0');
            return out;
        });
        t["DECIMAL"] = ScalarFn{2, 2, [](V a) -> R {
            const auto radix = to_number(a[1]);
            if (radix.is_error()) return radix;
            const std::string s(trim(a[0].to_text()));
            if (radix.num < 2 || radix.num >= 37 || s.empty()) return FormulaErr::Num;
            double out = 0;
            for (char c : s) {
                const int d = is_digit(c) ? c - '0' : is_alpha(c) ? std::toupper(static_cast<unsigned char>(c)) - 'A' + 10 : 99;
                if (d >= static_cast<int>(radix.num)) return FormulaErr::Num;
                out = out * std::trunc(radix.num) + d;
            }
            return out;
        }};

        // Dates: results are ISO text, so a cell shows a date without any formatting
        t["TODAY"] = ScalarFn{0, 0, [](V) -> R { return FormulaEngine::format_date(std::floor(local_now())); }};
        t["NOW"] = ScalarFn{0, 0, [](V) -> R { return FormulaEngine::format_date(local_now()); }};
        t["DATE"] = numeric(3, 3, [](N a) -> R {
            if (a[0] < 1900 || a[0] > 9999 || std::abs(a[1]) > 1e5 || std::abs(a[2]) > 1e6) return FormulaErr::Num;
            return FormulaEngine::format_date(date_serial(static_cast<int>(a[0]), static_cast<int>(std::floor(a[1])), static_cast<int>(std::floor(a[2]))));
        });
        t["DATEVALUE"] = ScalarFn{1, 1, [](V a) -> R {
            const auto d = FormulaEngine::parse_date(a[0].to_text());
            return d ? R(std::floor(*d)) : R(FormulaErr::Value);
        }};
        const auto part = [&t](const char* name, double (*f)(const DateParts&)) {
            t[name] = numeric(1, 1, [f](N a) -> R { return a[0] < 0 || a[0] > 2958465.999 ? R(FormulaErr::Num) : R(f(date_parts(a[0]))); });
        };
        part("YEAR", [](const DateParts& p) { return static_cast<double>(p.y); });
        part("MONTH", [](const DateParts& p) { return static_cast<double>(p.m); });
        part("DAY", [](const DateParts& p) { return static_cast<double>(p.d); });
        part("HOUR", [](const DateParts& p) { return std::floor(p.fraction * 24.0 + 1e-9); });
        part("MINUTE", [](const DateParts& p) { return std::fmod(std::floor(p.fraction * 1440.0 + 1e-7), 60.0); });
        part("SECOND", [](const DateParts& p) { return std::fmod(std::round(p.fraction * 86400.0), 60.0); });
        t["WEEKDAY"] = numeric(1, 2, [](N a) -> R {
            const double sunday0 = std::fmod(std::floor(a[0]) + 6.0, 7.0);
            const double mode = a.size() > 1 ? a[1] : 1.0;
            if (mode == 1) return sunday0 + 1;
            if (mode == 2) return std::fmod(sunday0 + 6.0, 7.0) + 1;
            if (mode == 3) return std::fmod(sunday0 + 6.0, 7.0);
            return FormulaErr::Num;
        });
        t["DAYS"] = numeric(2, 2, [](N a) -> R { return std::floor(a[0]) - std::floor(a[1]); });
        const auto month_step = [](bool end) {
            return numeric(2, 2, [end](N a) -> R {
                if (std::abs(a[1]) > 1e5) return FormulaErr::Num;
                const DateParts p = date_parts(a[0]);
                const int m = static_cast<int>(p.m) + static_cast<int>(std::trunc(a[1]));
                const double last = date_serial(p.y, m + 1, 0);
                return FormulaEngine::format_date(end ? last : std::min(last, date_serial(p.y, m, static_cast<int>(p.d))));
            });
        };
        t["EDATE"] = month_step(false);
        t["EOMONTH"] = month_step(true);
        t["DATEDIF"] = ScalarFn{3, 3, [](V a) -> R {
            const auto s = to_number(a[0]), e = to_number(a[1]);
            if (s.is_error()) return s;
            if (e.is_error()) return e;
            if (e.num < s.num) return FormulaErr::Num;
            const DateParts p = date_parts(s.num), q = date_parts(e.num);
            const int m = (q.y - p.y) * 12 + static_cast<int>(q.m) - static_cast<int>(p.m) - (q.d < p.d ? 1 : 0);
            const std::string unit = upper(trim(a[2].to_text()));
            if (unit == "D") return std::floor(e.num) - std::floor(s.num);
            if (unit == "M") return static_cast<double>(m);
            if (unit == "Y") return static_cast<double>(m / 12);
            if (unit == "YM") return static_cast<double>(m % 12);
            return FormulaErr::Num;
        }};

        // Finance
        const auto opt = [](N a, size_t i, double d = 0.0) { return a.size() > i ? a[i] : d; };
        t["PMT"] = numeric(3, 5, [opt](N a) -> R {
            const double type = opt(a, 4) != 0 ? 1.0 : 0.0;
            if (a[1] == 0) return FormulaErr::Num;
            const double unit = annuity(a[0], a[1], 1.0, 0, 0, type);
            return -annuity(a[0], a[1], 0, a[2], opt(a, 3), type) / unit;
        });
        t["FV"] = numeric(3, 5, [opt](N a) -> R { return -annuity(a[0], a[1], a[2], opt(a, 3), 0, opt(a, 4) != 0 ? 1.0 : 0.0); });
        t["PV"] = numeric(3, 5, [opt](N a) -> R {
            return -annuity(a[0], a[1], a[2], 0, opt(a, 3), opt(a, 4) != 0 ? 1.0 : 0.0) / std::pow(1.0 + a[0], a[1]);
        });
        t["NPER"] = numeric(3, 5, [opt](N a) -> R {
            const double fv = opt(a, 3);
            if (std::abs(a[0]) < 1e-12) return a[1] == 0 ? R(FormulaErr::Num) : R(-(a[2] + fv) / a[1]);
            const double p = a[1] * (1.0 + a[0] * (opt(a, 4) != 0 ? 1.0 : 0.0));
            const double q = (p - fv * a[0]) / (a[2] * a[0] + p);
            return q > 0 ? R(std::log(q) / std::log(1.0 + a[0])) : R(FormulaErr::Num);
        });
        t["RATE"] = numeric(3, 6, [opt](N a) -> R {
            if (a[0] <= 0) return FormulaErr::Num;
            const double fv = opt(a, 3), type = opt(a, 4) != 0 ? 1.0 : 0.0;
            const std::vector<double> v = a;
            return solve_rate([=](double r) { return annuity(r, v[0], v[1], v[2], fv, type); }, opt(a, 5, 0.1));
        });
        return t;
    }();
    return table;
}

// ---------------------------------------------------------------- Lookups

FormulaValue find_in_vector(const FormulaValue& key, const FormulaArray& v, int mode, bool wildcard, bool from_last = false) {
    // mode 0: exact; -1: exact or next smaller; 1: exact or next larger. Returns 0-based position.
    const size_t n = v.cells.size();
    std::optional<size_t> best;
    const bool pattern = wildcard && key.kind == Kind::Text && key.text.find_first_of("*?~") != std::string::npos;
    const std::string pat = pattern ? lower(key.text) : std::string();
    for (size_t k = 0; k < n; ++k) {
        const size_t i = from_last ? n - 1 - k : k;
        const FormulaValue& c = v.cells[i];
        if (c.is_error() || c.is_blank()) continue;
        if (pattern) {
            if (c.kind == Kind::Text && wildcard_match(pat, lower(c.text))) return static_cast<double>(i);
            continue;
        }
        if (c.kind != (key.is_blank() ? Kind::Number : key.kind)) continue;
        const int cmp = compare_values(c, key);
        if (cmp == 0) return static_cast<double>(i);
        if (mode != 0 && cmp == mode && (!best || compare_values(c, v.cells[*best]) == -mode)) best = i;
    }
    if (best) return static_cast<double>(*best);
    return FormulaErr::NotAvailable;
}

// ---------------------------------------------------------------- Evaluator

class Evaluator {
public:
    explicit Evaluator(const FormulaContext& ctx) : ctx_(ctx) {}

    FormulaArray eval(const FormulaNode& n) {
        switch (n.type) {
            case FormulaNode::Type::Literal: return n.literal;
            case FormulaNode::Type::Range: return read_range(n.range);
            case FormulaNode::Type::Unary:
                return map(eval(*n.args[0]), [&](const FormulaValue& v) -> FormulaValue {
                    const auto x = to_number(v);
                    return x.is_error() || n.name == "+" ? (x.is_error() ? x : v) : FormulaValue(-x.num);
                });
            case FormulaNode::Type::Percent:
                return map(eval(*n.args[0]), [](const FormulaValue& v) -> FormulaValue {
                    const auto x = to_number(v);
                    return x.is_error() ? x : FormulaValue(x.num / 100.0);
                });
            case FormulaNode::Type::Binary: return broadcast({eval(*n.args[0]), eval(*n.args[1])}, [&](const Values& v) { return binary(n.name, v[0], v[1]); });
            case FormulaNode::Type::Call: return call(n);
        }
        return FormulaErr::Parse;
    }

private:
    const ColumnStore* store_for(const FormulaRange& r) const {
        const auto idx = r.sheet.empty() ? std::optional<size_t>(ctx_.sheet) : ctx_.workbook->find_sheet(r.sheet);
        return idx && *idx < ctx_.workbook->sheet_count() ? &ctx_.workbook->sheets()[*idx].store : nullptr;
    }

    // Whole-column ranges stop at the last used row of the workbook, so that
    // several of them in one formula still have the same height.
    FormulaRange clipped(FormulaRange r) const {
        if (r.r1 >= kMaxSheetRows - 1) {
            size_t rows = 1;
            for (const auto& tab : ctx_.workbook->sheets()) rows = std::max(rows, tab.store.used_extent().second);
            r.r1 = std::max(r.r0, rows - 1);
        }
        return r;
    }

    FormulaArray read_range(const FormulaRange& raw) const {
        const ColumnStore* st = store_for(raw);
        if (!st) return FormulaErr::Ref;
        const FormulaRange r = clipped(raw);
        const size_t rows = r.r1 - r.r0 + 1, cols = r.c1 - r.c0 + 1;
        if (rows * cols > 4000000) return FormulaErr::Num;
        FormulaArray out(rows, cols);
        out.from_range = true;
        for (size_t i = 0; i < rows; ++i) {
            for (size_t j = 0; j < cols; ++j) out.at(i, j) = FormulaValue::from_cell(st->get_cell(r.c0 + static_cast<uint32_t>(j), r.r0 + i));
        }
        return out;
    }

    template <typename Fn>
    static FormulaArray map(FormulaArray a, Fn fn) {
        for (auto& c : a.cells) c = fn(c);
        a.from_range = false;
        return a;
    }

    template <typename Fn>
    static FormulaArray broadcast(const Arrays& args, Fn fn) {
        size_t rows = 1, cols = 1;
        for (const auto& a : args) { rows = std::max(rows, a.rows); cols = std::max(cols, a.cols); }
        FormulaArray out(rows, cols);
        Values v(args.size());
        for (size_t r = 0; r < rows; ++r) {
            for (size_t c = 0; c < cols; ++c) {
                bool fits = true;
                for (size_t i = 0; i < args.size(); ++i) {
                    const auto& a = args[i];
                    const size_t ar = a.rows == 1 ? 0 : r, ac = a.cols == 1 ? 0 : c;
                    if (ar >= a.rows || ac >= a.cols) { fits = false; break; }
                    v[i] = a.at(ar, ac);
                }
                out.at(r, c) = fits ? fn(v) : FormulaValue(FormulaErr::NotAvailable);
            }
        }
        return out;
    }

    static FormulaValue binary(const std::string& op, const FormulaValue& a, const FormulaValue& b) {
        if (a.is_error()) return a;
        if (b.is_error()) return b;
        if (op == "&") return a.to_text() + b.to_text();
        if (op == "=" || op == "<>" || op[0] == '<' || op[0] == '>') {
            const int c = compare_values(a, b);
            const bool r = op == "=" ? c == 0 : op == "<>" ? c != 0 : op == "<" ? c < 0 : op == ">" ? c > 0 : op == "<=" ? c <= 0 : c >= 0;
            return FormulaValue::boolean(r);
        }
        const auto x = to_number(a), y = to_number(b);
        if (x.is_error()) return x;
        if (y.is_error()) return y;
        switch (op[0]) {
            // Date + days and date - days stay dates; date - date is a number of days
            case '+': return is_date_text(a) != is_date_text(b) ? FormulaValue(FormulaEngine::format_date(x.num + y.num)) : number_or_error(x.num + y.num);
            case '-': return is_date_text(a) && !is_date_text(b) ? FormulaValue(FormulaEngine::format_date(x.num - y.num)) : number_or_error(x.num - y.num);
            case '*': return number_or_error(x.num * y.num);
            case '/': return y.num == 0.0 ? FormulaValue(FormulaErr::DivZero) : number_or_error(x.num / y.num);
            default:
                if (x.num == 0.0 && y.num < 0.0) return FormulaErr::DivZero;
                return number_or_error(std::pow(x.num, y.num));
        }
    }

    FormulaArray call(const FormulaNode& n) {
        const std::string& fn = n.name;
        const auto& a = n.args;

        // Lazy functions: only the branch that is needed is evaluated
        if (fn == "IF" && (a.size() == 2 || a.size() == 3)) {
            const FormulaArray cond = eval(*a[0]);
            if (cond.is_scalar()) {
                const auto b = to_bool(cond.cells[0]);
                if (b.is_error()) return b;
                if (b.num != 0.0) return eval(*a[1]);
                return a.size() == 3 ? eval(*a[2]) : FormulaArray(FormulaValue::boolean(false));
            }
            return broadcast({cond, eval(*a[1]), a.size() == 3 ? eval(*a[2]) : FormulaArray(FormulaValue::boolean(false))}, [](const Values& v) {
                const auto b = to_bool(v[0]);
                return b.is_error() ? b : (b.num != 0.0 ? v[1] : v[2]);
            });
        }
        if ((fn == "IFERROR" || fn == "IFNA") && a.size() == 2) {
            const FormulaArray v = eval(*a[0]);
            const auto caught = [&](const FormulaValue& c) { return c.is_error() && (fn == "IFERROR" || c.err == FormulaErr::NotAvailable); };
            if (std::none_of(v.cells.begin(), v.cells.end(), caught)) return v;
            if (v.is_scalar()) return eval(*a[1]);
            return broadcast({v, eval(*a[1])}, [&](const Values& x) { return caught(x[0]) ? x[1] : x[0]; });
        }
        if (fn == "IFS" && a.size() >= 2 && a.size() % 2 == 0) {
            for (size_t i = 0; i < a.size(); i += 2) {
                const auto b = to_bool(scalar(*a[i]));
                if (b.is_error()) return b;
                if (b.num != 0.0) return eval(*a[i + 1]);
            }
            return FormulaErr::NotAvailable;
        }
        if (fn == "CHOOSE" && a.size() >= 2) {
            const auto i = to_number(scalar(*a[0]));
            if (i.is_error()) return i;
            if (i.num < 1 || i.num >= static_cast<double>(a.size())) return FormulaErr::Value;
            return eval(*a[static_cast<size_t>(i.num)]);
        }
        if (fn == "SWITCH" && a.size() >= 3) {
            const auto key = scalar(*a[0]);
            if (key.is_error()) return key;
            size_t i = 1;
            for (; i + 1 < a.size(); i += 2) {
                const auto c = scalar(*a[i]);
                if (!c.is_error() && compare_values(key, c) == 0) return eval(*a[i + 1]);
            }
            return i < a.size() ? eval(*a[i]) : FormulaArray(FormulaErr::NotAvailable);
        }
        if ((fn == "ROW" || fn == "COLUMN") && a.size() <= 1) {
            const bool row = fn == "ROW";
            if (a.empty()) return static_cast<double>(row ? ctx_.row + 1 : ctx_.col + 1);
            if (a[0]->type != FormulaNode::Type::Range) return FormulaErr::Value;
            const FormulaRange r = clipped(a[0]->range);
            FormulaArray out(row ? r.r1 - r.r0 + 1 : 1, row ? 1 : r.c1 - r.c0 + 1);
            for (size_t i = 0; i < out.cells.size(); ++i) out.cells[i] = static_cast<double>((row ? r.r0 : r.c0) + i + 1);
            return out;
        }
        if (fn == "SUM") { // Pure numeric columns go through the SIMD kernels of ColumnStore
            double total = 0.0;
            bool fast = !a.empty();
            for (const auto& arg : a) {
                const ColumnStore* st = arg->type == FormulaNode::Type::Range ? store_for(arg->range) : nullptr;
                for (uint32_t c = arg->range.c0; fast && st && c <= arg->range.c1; ++c) fast = !st->has_text(c);
                if (!st) fast = false;
                for (uint32_t c = arg->range.c0; fast && c <= arg->range.c1; ++c) total += st->sum_column(c, arg->range.r0, arg->range.r1);
            }
            if (fast) return number_or_error(total);
        }

        Arrays args;
        args.reserve(a.size());
        for (const auto& arg : a) args.push_back(eval(*arg));

        const auto& scalars = scalar_functions();
        if (const auto it = scalars.find(fn); it != scalars.end()) {
            const ScalarFn& f = it->second;
            if (args.size() < f.min_args || args.size() > f.max_args) return FormulaErr::Value;
            if (args.empty()) return f.fn({});
            return broadcast(args, [&](const Values& v) -> FormulaValue {
                if (!f.sees_errors) {
                    for (const auto& x : v) if (x.is_error()) return x;
                }
                return f.fn(v);
            });
        }
        return aggregate(fn, args);
    }

    FormulaValue scalar(const FormulaNode& n) {
        const FormulaArray v = eval(n);
        return v.is_scalar() ? v.cells[0] : FormulaValue(FormulaErr::Value);
    }

    static FormulaValue scalar(const Arrays& a, size_t i, FormulaValue fallback = {}) {
        if (i >= a.size()) return fallback;
        return a[i].is_scalar() ? a[i].cells[0] : FormulaValue(FormulaErr::Value);
    }

    // Functions that take ranges as a whole
    FormulaArray aggregate(const std::string& fn, const Arrays& a) {
        const size_t argc = a.size();
        const auto is = [&](std::initializer_list<const char*> names) {
            return std::any_of(names.begin(), names.end(), [&](const char* x) { return fn == x; });
        };

        if (is({"SUM", "AVERAGE", "MIN", "MAX", "PRODUCT", "SUMSQ", "MEDIAN", "MODE", "MODE.SNGL", "STDEV", "STDEV.S", "STDEV.P", "VAR", "VAR.S", "VAR.P", "GCD", "LCM"}) && argc >= 1) {
            const Numbers n = gather(a);
            if (n.error) return *n.error;
            return number_list(fn, n.v);
        }
        if (fn == "COUNT") {
            double c = 0;
            for (const auto& arr : a) {
                for (const auto& v : arr.cells) c += v.is_number() || (!arr.from_range && !v.is_error() && !v.is_blank() && !to_number(v).is_error()) ? 1 : 0;
            }
            return c;
        }
        if (fn == "COUNTA") {
            double c = 0;
            for (const auto& arr : a) c += static_cast<double>(std::count_if(arr.cells.begin(), arr.cells.end(), [](const auto& v) { return !v.is_blank(); }));
            return c;
        }
        if (fn == "COUNTBLANK" && argc == 1) {
            return static_cast<double>(std::count_if(a[0].cells.begin(), a[0].cells.end(), [](const auto& v) { return v.is_blank() || (v.kind == Kind::Text && v.text.empty()); }));
        }
        if (is({"AND", "OR", "XOR"}) && argc >= 1) {
            size_t yes = 0, total = 0;
            for (const auto& arr : a) {
                for (const auto& v : arr.cells) {
                    if (v.is_error()) return v;
                    if (arr.from_range && !arr.is_scalar() && (v.is_blank() || v.kind == Kind::Text)) continue;
                    const auto b = to_bool(v);
                    if (b.is_error()) return b;
                    ++total;
                    yes += b.num != 0.0 ? 1U : 0U;
                }
            }
            if (total == 0) return FormulaErr::Value;
            return FormulaValue::boolean(fn == "AND" ? yes == total : fn == "OR" ? yes > 0 : yes % 2 == 1);
        }
        if (is({"PERCENTILE", "PERCENTILE.INC", "QUARTILE", "QUARTILE.INC", "LARGE", "SMALL"}) && argc == 2) {
            Numbers n = gather(a, 0, 1);
            const auto k = to_number(scalar(a, 1));
            if (n.error) return *n.error;
            if (k.is_error()) return k;
            if (n.v.empty()) return FormulaErr::Num;
            std::sort(n.v.begin(), n.v.end());
            if (fn == "LARGE" || fn == "SMALL") {
                const double i = std::ceil(k.num);
                if (i < 1 || i > static_cast<double>(n.v.size())) return FormulaErr::Num;
                return fn == "SMALL" ? n.v[static_cast<size_t>(i) - 1] : n.v[n.v.size() - static_cast<size_t>(i)];
            }
            const double p = fn.starts_with("Q") ? std::trunc(k.num) / 4.0 : k.num;
            if (p < 0 || p > 1) return FormulaErr::Num;
            const double pos = p * static_cast<double>(n.v.size() - 1);
            const auto lo = static_cast<size_t>(pos);
            const size_t hi = std::min(lo + 1, n.v.size() - 1);
            return n.v[lo] + (pos - static_cast<double>(lo)) * (n.v[hi] - n.v[lo]);
        }
        if (is({"RANK", "RANK.EQ"}) && (argc == 2 || argc == 3)) {
            const auto x = to_number(scalar(a, 0)), order = to_number(scalar(a, 2, 0.0));
            const Numbers n = gather(a, 1, 2);
            if (x.is_error()) return x;
            if (order.is_error()) return order;
            if (n.error) return *n.error;
            size_t ahead = 0;
            bool found = false;
            for (double v : n.v) {
                if (numbers_equal(v, x.num)) found = true;
                else if (order.num != 0 ? v < x.num : v > x.num) ++ahead;
            }
            return found ? FormulaValue(static_cast<double>(ahead + 1)) : FormulaValue(FormulaErr::NotAvailable);
        }
        if (is({"CORREL", "PEARSON", "SLOPE", "INTERCEPT", "RSQ", "LINEST"}) && argc == 2) {
            std::vector<double> y, x;
            if (const auto e = gather_pairs(a[0], a[1], y, x)) return *e;
            if (x.size() < 2) return FormulaErr::DivZero;
            const double mx = mean_of(x), my = mean_of(y), sxx = sq_dev(x), syy = sq_dev(y);
            double sxy = 0;
            for (size_t i = 0; i < x.size(); ++i) sxy += (x[i] - mx) * (y[i] - my);
            const bool needs_y = is({"CORREL", "PEARSON", "RSQ"});
            if (sxx == 0 || (needs_y && syy == 0)) return FormulaErr::DivZero;
            const double slope = sxy / sxx, r = syy == 0 ? 0.0 : sxy / std::sqrt(sxx * syy);
            if (fn == "SLOPE") return slope;
            if (fn == "INTERCEPT") return my - slope * mx;
            if (fn == "RSQ") return r * r;
            if (fn != "LINEST") return r;
            FormulaArray out(1, 3); // slope, intercept, r^2
            out.cells = {slope, my - slope * mx, r * r};
            return out;
        }
        if (fn == "SUMPRODUCT" && argc >= 1) {
            double total = 0;
            for (size_t i = 0; i < a[0].cells.size(); ++i) {
                double p = 1;
                for (const auto& arr : a) {
                    if (arr.rows != a[0].rows || arr.cols != a[0].cols) return FormulaErr::Value;
                    if (arr.cells[i].is_error()) return arr.cells[i];
                    p *= arr.cells[i].is_number() ? arr.cells[i].num : (argc == 1 && arr.cells[i].kind == Kind::Bool && !arr.from_range ? arr.cells[i].num : 0.0);
                }
                total += p;
            }
            return number_or_error(total);
        }
        if (is({"SUMIF", "COUNTIF", "AVERAGEIF"}) && argc >= 2 && argc <= 3) {
            if (fn == "COUNTIF" && argc != 2) return FormulaErr::Value;
            return conditional(fn.substr(0, fn.size() - 2), fn == "COUNTIF" ? nullptr : &a[argc - 1 == 2 ? 2 : 0], {{&a[0], scalar(a, 1)}});
        }
        if (is({"SUMIFS", "AVERAGEIFS", "MAXIFS", "MINIFS", "COUNTIFS"})) {
            const size_t first = fn == "COUNTIFS" ? 0 : 1;
            if (argc < first + 2 || (argc - first) % 2 != 0) return FormulaErr::Value;
            std::vector<std::pair<const FormulaArray*, FormulaValue>> tests;
            for (size_t i = first; i < argc; i += 2) tests.emplace_back(&a[i], scalar(a, i + 1));
            return conditional(fn.substr(0, fn.size() - 3), first == 1 ? &a[0] : nullptr, tests);
        }
        if (is({"CONCAT", "CONCATENATE"}) && argc >= 1) {
            std::string out;
            for (const auto& arr : a) for (const auto& v : arr.cells) { if (v.is_error()) return v; out += v.to_text(); }
            return out;
        }
        if (fn == "TEXTJOIN" && argc >= 3) {
            const auto delim = scalar(a, 0), skip = to_bool(scalar(a, 1));
            if (delim.is_error()) return delim;
            if (skip.is_error()) return skip;
            std::string out;
            bool first = true;
            for (size_t i = 2; i < argc; ++i) {
                for (const auto& v : a[i].cells) {
                    if (v.is_error()) return v;
                    const std::string s = v.to_text();
                    if (s.empty() && skip.num != 0.0) continue;
                    if (!first) out += delim.to_text();
                    out += s;
                    first = false;
                }
            }
            return out;
        }
        if (fn == "ROWS" && argc == 1) return static_cast<double>(a[0].rows);
        if (fn == "COLUMNS" && argc == 1) return static_cast<double>(a[0].cols);
        if (is({"VLOOKUP", "HLOOKUP"}) && (argc == 3 || argc == 4)) {
            const bool vertical = fn == "VLOOKUP";
            const auto key = scalar(a, 0), idx = to_number(scalar(a, 2)), approx = to_bool(scalar(a, 3, FormulaValue::boolean(true)));
            if (key.is_error()) return key;
            if (idx.is_error()) return idx;
            if (approx.is_error()) return approx;
            const FormulaArray& t = a[1];
            if (idx.num < 1) return FormulaErr::Value;
            if (idx.num >= static_cast<double>(vertical ? t.cols : t.rows) + 1) return FormulaErr::Ref;
            FormulaArray keys = vertical ? column_of(t, 0) : row_of(t, 0);
            const auto hit = find_in_vector(key, keys, approx.num != 0.0 ? -1 : 0, approx.num == 0.0);
            if (hit.is_error()) return hit;
            const auto i = static_cast<size_t>(hit.num), j = static_cast<size_t>(idx.num) - 1;
            return vertical ? t.at(i, j) : t.at(j, i);
        }
        if (fn == "XLOOKUP" && argc >= 3 && argc <= 6) {
            const auto key = scalar(a, 0), mode = to_number(scalar(a, 4, 0.0)), dir = to_number(scalar(a, 5, 1.0));
            if (key.is_error()) return key;
            if (mode.is_error()) return mode;
            if (dir.is_error()) return dir;
            const FormulaArray& keys = a[1];
            const FormulaArray& ret = a[2];
            if (keys.rows != 1 && keys.cols != 1) return FormulaErr::Value;
            const bool vertical = keys.cols == 1;
            if (vertical ? ret.rows != keys.rows : ret.cols != keys.cols) return FormulaErr::Value;
            const auto hit = find_in_vector(key, keys, mode.num == -1 ? -1 : mode.num == 1 ? 1 : 0, mode.num == 2, dir.num < 0);
            if (hit.is_error()) return argc > 3 && !a[3].cells[0].is_blank() ? a[3] : FormulaArray(hit);
            return vertical ? row_of(ret, static_cast<size_t>(hit.num)) : column_of(ret, static_cast<size_t>(hit.num));
        }
        if (fn == "MATCH" && (argc == 2 || argc == 3)) {
            const auto key = scalar(a, 0), type = to_number(scalar(a, 2, 1.0));
            if (key.is_error()) return key;
            if (type.is_error()) return type;
            if (a[1].rows != 1 && a[1].cols != 1) return FormulaErr::NotAvailable;
            const auto hit = find_in_vector(key, a[1], type.num > 0 ? -1 : type.num < 0 ? 1 : 0, type.num == 0);
            return hit.is_error() ? hit : FormulaValue(hit.num + 1);
        }
        if (fn == "INDEX" && (argc == 2 || argc == 3)) {
            auto r = to_number(scalar(a, 1)), c = to_number(scalar(a, 2, 0.0));
            if (r.is_error()) return r;
            if (c.is_error()) return c;
            if (argc == 2 && a[0].rows == 1) std::swap(r, c); // INDEX(row, n) counts along the row
            if (r.num < 0 || c.num < 0) return FormulaErr::Value;
            if (r.num >= static_cast<double>(a[0].rows) + 1 || c.num >= static_cast<double>(a[0].cols) + 1) return FormulaErr::Ref;
            const auto ri = static_cast<size_t>(r.num), ci = static_cast<size_t>(c.num);
            if (ri == 0 && ci == 0) return a[0];
            if (ri == 0) return column_of(a[0], ci - 1);
            if (ci == 0) return row_of(a[0], ri - 1);
            return a[0].at(ri - 1, ci - 1);
        }
        if (fn == "NPV" && argc >= 2) {
            const auto rate = to_number(scalar(a, 0));
            const Numbers n = gather(a, 1);
            if (rate.is_error()) return rate;
            if (n.error) return *n.error;
            if (rate.num == -1.0) return FormulaErr::DivZero;
            double v = 0, d = 1;
            for (double cf : n.v) { d *= 1.0 + rate.num; v += cf / d; }
            return number_or_error(v);
        }
        if (fn == "IRR" && (argc == 1 || argc == 2)) {
            const Numbers n = gather(a, 0, 1);
            const auto guess = to_number(scalar(a, 1, 0.1));
            if (n.error) return *n.error;
            if (guess.is_error()) return guess;
            const bool pos = std::any_of(n.v.begin(), n.v.end(), [](double x) { return x > 0; });
            const bool neg = std::any_of(n.v.begin(), n.v.end(), [](double x) { return x < 0; });
            if (!pos || !neg) return FormulaErr::Num;
            return solve_rate([&](double r) {
                double v = 0, d = 1;
                for (double cf : n.v) { v += cf / d; d *= 1.0 + r; }
                return v;
            }, guess.num);
        }
        if (fn == "SQL" && (argc == 1 || argc == 2)) return run_sql(a);
        return FormulaErr::Name;
    }

    static FormulaArray number_list(const std::string& fn, std::vector<double> v) {
        const double n = static_cast<double>(v.size());
        if (fn == "SUM") return number_or_error(std::accumulate(v.begin(), v.end(), 0.0));
        if (fn == "SUMSQ") return number_or_error(std::inner_product(v.begin(), v.end(), v.begin(), 0.0));
        if (fn == "PRODUCT") return v.empty() ? FormulaValue(0.0) : number_or_error(std::accumulate(v.begin(), v.end(), 1.0, std::multiplies<>()));
        if (fn == "MIN") return v.empty() ? 0.0 : *std::min_element(v.begin(), v.end());
        if (fn == "MAX") return v.empty() ? 0.0 : *std::max_element(v.begin(), v.end());
        if (fn == "AVERAGE") return v.empty() ? FormulaValue(FormulaErr::DivZero) : number_or_error(mean_of(v));
        if (fn == "MEDIAN") {
            if (v.empty()) return FormulaErr::Num;
            std::sort(v.begin(), v.end());
            const size_t m = v.size() / 2;
            return v.size() % 2 == 1 ? v[m] : 0.5 * (v[m - 1] + v[m]);
        }
        if (fn.starts_with("MODE")) {
            std::map<double, size_t> counts;
            for (double x : v) ++counts[x];
            size_t best = 1;
            FormulaValue out = FormulaErr::NotAvailable;
            for (double x : v) if (counts[x] > best) { best = counts[x]; out = x; }
            return out;
        }
        if (fn == "GCD" || fn == "LCM") {
            uint64_t acc = fn == "GCD" ? 0 : 1;
            for (double x : v) {
                if (x < 0 || x > 9007199254740991.0) return FormulaErr::Num;
                const auto u = static_cast<uint64_t>(x);
                acc = fn == "GCD" ? std::gcd(acc, u) : std::lcm(acc, u);
                if (acc > 9007199254740991ULL) return FormulaErr::Num;
            }
            return static_cast<double>(acc);
        }
        const bool population = fn.ends_with(".P");
        if (n < (population ? 1 : 2)) return FormulaErr::DivZero;
        const double var = sq_dev(v) / (population ? n : n - 1);
        return fn.starts_with("STDEV") ? std::sqrt(var) : var;
    }

    static FormulaArray conditional(const std::string& op, const FormulaArray* target, const std::vector<std::pair<const FormulaArray*, FormulaValue>>& tests) {
        const FormulaArray& shape = *tests[0].first;
        std::vector<Criterion> criteria;
        for (const auto& [range, crit] : tests) {
            if (crit.is_error()) return crit;
            if (range->rows != shape.rows || range->cols != shape.cols) return FormulaErr::Value;
            criteria.emplace_back(crit);
        }
        if (target && (target->rows != shape.rows || target->cols != shape.cols)) return FormulaErr::Value;
        double total = 0, best = 0, count = 0;
        for (size_t i = 0; i < shape.cells.size(); ++i) {
            bool ok = true;
            for (size_t t = 0; ok && t < tests.size(); ++t) ok = criteria[t].matches(tests[t].first->cells[i]);
            if (!ok) continue;
            if (!target) { ++count; continue; }
            const FormulaValue& v = target->cells[i];
            if (v.is_error()) return v;
            if (!v.is_number()) continue;
            total += v.num;
            best = count == 0 ? v.num : (op == "MAX" ? std::max(best, v.num) : std::min(best, v.num));
            ++count;
        }
        if (op == "COUNT") return count;
        if (op == "SUM") return total;
        if (op == "AVERAGE") return count == 0 ? FormulaValue(FormulaErr::DivZero) : FormulaValue(total / count);
        return best;
    }

    static FormulaArray row_of(const FormulaArray& t, size_t r) {
        FormulaArray out(1, t.cols);
        for (size_t c = 0; c < t.cols; ++c) out.at(0, c) = t.at(r, c);
        out.from_range = t.from_range;
        return out;
    }
    static FormulaArray column_of(const FormulaArray& t, size_t c) {
        FormulaArray out(t.rows, 1);
        for (size_t r = 0; r < t.rows; ++r) out.at(r, 0) = t.at(r, c);
        out.from_range = t.from_range;
        return out;
    }

    // Result table of a query: a header row, then the rows. A single value comes without its header.
    FormulaArray run_sql(const Arrays& a) const {
        const auto sql = scalar(a, 0), db = scalar(a, 1, "");
        if (sql.is_error()) return sql;
        if (db.is_error()) return db;
        if (!ctx_.sql) return FormulaErr::Name;
        const SQLResultTable t = ctx_.sql->execute_query(sql.to_text(), db.to_text());
        if (t.column_names.empty()) return FormulaErr::Value;
        FormulaArray out(t.rows.size() + 1, t.column_names.size());
        for (size_t c = 0; c < t.column_names.size(); ++c) out.at(0, c) = t.column_names[c];
        for (size_t r = 0; r < t.rows.size(); ++r) {
            for (size_t c = 0; c < std::min(t.rows[r].size(), out.cols); ++c) out.at(r + 1, c) = FormulaValue::from_cell(t.rows[r][c]);
        }
        if (t.rows.size() == 1 && t.column_names.size() == 1) return out.at(1, 0);
        return out;
    }

    const FormulaContext& ctx_;
};

} // namespace

// ---------------------------------------------------------------- Public API

const char* error_text(FormulaErr e) noexcept {
    for (const auto& [name, err] : kErrorNames) if (err == e) return name;
    return "#ERROR!";
}

FormulaValue FormulaValue::from_cell(const CellValue& v) {
    if (std::holds_alternative<double>(v)) return std::get<double>(v);
    if (std::holds_alternative<std::monostate>(v)) return {};
    const std::string& s = std::get<std::string>(v);
    if (s == "TRUE" || s == "FALSE") return boolean(s == "TRUE");
    if (!s.empty() && s[0] == '#') {
        for (const auto& [name, err] : kErrorNames) if (s == name) return err;
    }
    return s;
}

CellValue FormulaValue::to_cell() const {
    if (kind == Kind::Number) return num;
    if (kind == Kind::Blank) return 0.0; // =A1 of an empty cell shows 0
    return to_text();
}

std::string FormulaValue::to_text() const {
    switch (kind) {
        case Kind::Blank: return {};
        case Kind::Bool: return num != 0.0 ? "TRUE" : "FALSE";
        case Kind::Error: return error_text(err);
        case Kind::Text: return text;
        case Kind::Number: break;
    }
    if (num == 0.0) return "0";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.15g", num);
    return buf;
}

FormulaNodePtr FormulaEngine::parse(std::string_view formula) {
    formula = trim(formula);
    if (formula.empty() || formula.front() != '=') return nullptr;
    return Parser(formula.substr(1)).run();
}

FormulaArray FormulaEngine::evaluate(const FormulaNode& node, const FormulaContext& ctx) {
    return Evaluator(ctx).eval(node);
}

void FormulaEngine::collect_ranges(const FormulaNode& node, std::vector<FormulaRange>& out) {
    // ROW(A1) and COLUMN(A1) look only at the address, so they create no dependency
    if (node.type == FormulaNode::Type::Call && (node.name == "ROW" || node.name == "COLUMN")) return;
    if (node.type == FormulaNode::Type::Range) out.push_back(node.range);
    for (const auto& a : node.args) collect_ranges(*a, out);
}

std::string FormulaEngine::column_name(uint32_t col) {
    std::string out;
    for (uint64_t c = static_cast<uint64_t>(col) + 1; c > 0; c = (c - 1) / 26) out.insert(out.begin(), static_cast<char>('A' + (c - 1) % 26));
    return out;
}

std::string FormulaEngine::cell_name(uint32_t col, size_t row) { return column_name(col) + std::to_string(row + 1); }

std::string FormulaEngine::shift_references(std::string_view f, int64_t d_col, int64_t d_row) {
    std::string out;
    for (size_t i = 0; i < f.size();) {
        const char c = f[i];
        if (c == '"' || c == '\'') { // Text and quoted sheet names are copied as they are
            const size_t end = f.find(c, i + 1);
            const size_t stop = end == std::string_view::npos ? f.size() : end + 1;
            out += f.substr(i, stop - i);
            i = stop;
            continue;
        }
        if (c == '$' || is_name_char(c)) {
            size_t j = i;
            while (j < f.size() && (is_name_char(f[j]) || f[j] == '$')) ++j;
            const auto ref = (j < f.size() && (f[j] == '(' || f[j] == '!')) ? std::nullopt : read_ref(f.substr(i));
            const auto column = !ref && ((j < f.size() && f[j] == ':') || (i > 0 && f[i - 1] == ':')) ? read_column(f.substr(i)) : std::nullopt;
            if (ref || column) {
                const bool abs_col = ref ? ref->abs_col : c == '$';
                const int64_t nc = static_cast<int64_t>(ref ? ref->col : column->first) + (abs_col ? 0 : d_col);
                const int64_t nr = ref ? static_cast<int64_t>(ref->row) + (ref->abs_row ? 0 : d_row) : 0;
                if (nc < 0 || nr < 0 || nc >= static_cast<int64_t>(kMaxSheetCols) || nr >= static_cast<int64_t>(kMaxSheetRows)) out += "#REF!";
                else {
                    out += (abs_col ? "$" : "") + column_name(static_cast<uint32_t>(nc));
                    if (ref) out += (ref->abs_row ? "$" : "") + std::to_string(nr + 1);
                }
            } else {
                out += f.substr(i, j - i);
            }
            i = j;
            continue;
        }
        out.push_back(c);
        ++i;
    }
    return out;
}

std::string FormulaEngine::rename_sheet(std::string_view f, std::string_view from, std::string_view to) {
    const std::string target = lower(from);
    std::string quoted = "'";
    for (char c : to) { if (c == '\'') quoted.push_back('\''); quoted.push_back(c); }
    quoted += "'!";
    std::string out;
    for (size_t i = 0; i < f.size();) {
        size_t j = i;
        std::string name;
        if (f[i] == '"') {
            j = std::min(f.find('"', i + 1), f.size() - 1) + 1;
        } else if (f[i] == '\'') {
            for (j = i + 1; j < f.size(); ++j) {
                if (f[j] == '\'') { if (j + 1 < f.size() && f[j + 1] == '\'') ++j; else { ++j; break; } }
                name.push_back(f[j]);
            }
        } else if (is_name_char(f[i])) {
            while (j < f.size() && is_name_char(f[j])) name.push_back(f[j++]);
        } else {
            ++j;
        }
        if (!name.empty() && j < f.size() && f[j] == '!' && lower(name) == target) { out += quoted; i = j + 1; }
        else { out += f.substr(i, j - i); i = j; }
    }
    return out;
}

std::optional<double> FormulaEngine::parse_date(std::string_view raw) {
    const std::string s(trim(raw));
    if (s.size() < 8 || s.size() > 19 || !is_digit(s[0])) return std::nullopt;
    int y = 0, m = 0, d = 0, used = 0;
    if (std::sscanf(s.c_str(), "%4d-%2d-%2d%n", &y, &m, &d, &used) != 3 || used == 0) {
        used = 0;
        if (std::sscanf(s.c_str(), "%2d/%2d/%4d%n", &m, &d, &y, &used) != 3 || used == 0) return std::nullopt;
    }
    using namespace std::chrono;
    if (y < 1900 || y > 9999 || m < 1 || d < 1 || !(year{y} / m / d).ok()) return std::nullopt;
    double fraction = 0;
    if (static_cast<size_t>(used) < s.size()) {
        int hh = 0, mm = 0, ss = 0, tail = 0;
        const char* rest = s.c_str() + used;
        if ((*rest != ' ' && *rest != 'T') || std::sscanf(rest + 1, "%2d:%2d%n", &hh, &mm, &tail) != 2) return std::nullopt;
        rest += 1 + tail;
        if (*rest == ':' && std::sscanf(rest + 1, "%2d%n", &ss, &tail) == 1) rest += 1 + tail;
        if (*rest != '\0' || hh > 23 || mm > 59 || ss > 59 || hh < 0 || mm < 0 || ss < 0) return std::nullopt;
        fraction = (hh * 3600 + mm * 60 + ss) / 86400.0;
    }
    return date_serial(y, m, d) + fraction;
}

std::string FormulaEngine::format_date(double serial) {
    if (!(serial >= 0 && serial < 2958466)) return error_text(FormulaErr::Num);
    double secs = std::round((serial - std::floor(serial)) * 86400.0);
    double day = std::floor(serial);
    if (secs >= 86400.0) { secs = 0; ++day; }
    const DateParts p = date_parts(day);
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", p.y, p.m, p.d);
    if (secs == 0) return buf;
    const int t = static_cast<int>(secs);
    char full[64];
    std::snprintf(full, sizeof(full), "%s %02d:%02d:%02d", buf, t / 3600, t / 60 % 60, t % 60);
    return full;
}

// ---------------------------------------------------------------- Recalculation

std::string FormulaKey::str() const {
    return std::to_string(sheet) + ":" + std::to_string(col) + ":" + std::to_string(row);
}

std::optional<FormulaKey> FormulaKey::parse(std::string_view s) {
    unsigned long long a = 0, b = 0, c = 0;
    char tail = 0;
    if (std::sscanf(std::string(s).c_str(), "%llu:%llu:%llu%c", &a, &b, &c, &tail) != 3) return std::nullopt;
    if (b >= kMaxSheetCols || c >= kMaxSheetRows) return std::nullopt;
    return FormulaKey{static_cast<size_t>(a), static_cast<uint32_t>(b), static_cast<size_t>(c)};
}

void WorkbookCalculator::clear_spill(WorkbookStore& wb, const FormulaKey& key) {
    const auto it = spills_.find(key);
    if (it == spills_.end()) return;
    if (key.sheet < wb.sheet_count()) {
        auto& st = wb.sheet_at(key.sheet).store;
        for (size_t r = 0; r < it->second.rows; ++r) {
            for (size_t c = 0; c < it->second.cols; ++c) {
                if (r != 0 || c != 0) st.clear_cell(key.col + static_cast<uint32_t>(c), key.row + r);
            }
        }
    }
    spills_.erase(it);
}

void WorkbookCalculator::forget(WorkbookStore& wb, const FormulaKey& key) {
    clear_spill(wb, key);
    // An edit inside another formula's overflow takes the cell away from that formula
    for (auto it = spills_.begin(); it != spills_.end();) {
        const FormulaKey k = it->first;
        const Spill s = it->second;
        ++it;
        if (k.sheet == key.sheet && key.col >= k.col && key.row >= k.row && key.col - k.col < s.cols && key.row - k.row < s.rows) clear_spill(wb, k);
    }
}

bool WorkbookCalculator::is_spilled(const FormulaKey& cell) const {
    for (const auto& [k, s] : spills_) {
        if (k.sheet == cell.sheet && k != cell && cell.col >= k.col && cell.row >= k.row &&
            cell.col - k.col < s.cols && cell.row - k.row < s.rows) return true;
    }
    return false;
}

// Returns true if the overflow of an array result changed any neighbouring cell
bool WorkbookCalculator::write_result(WorkbookStore& wb, const FormulaKey& key, const FormulaArray& res, const std::map<FormulaKey, FormulaNodePtr>& nodes) {
    auto& st = wb.sheet_at(key.sheet).store;
    if (res.is_scalar()) {
        const bool had_spill = spills_.contains(key);
        clear_spill(wb, key);
        st.set_value(key.col, key.row, res.cells[0].to_cell());
        return had_spill;
    }
    const auto cell_of = [](const FormulaValue& v) { return v.is_blank() ? CellValue{} : v.to_cell(); };
    // Cells written by the previous run of this formula are its own; everything else
    // that is occupied blocks the overflow, unless it already shows the same value.
    const auto old = spills_.find(key);
    bool changed = false;
    for (size_t r = 0; r < res.rows; ++r) {
        for (size_t c = 0; c < res.cols; ++c) {
            if (r == 0 && c == 0) continue;
            const uint32_t col = key.col + static_cast<uint32_t>(c);
            const size_t row = key.row + r;
            const bool own = old != spills_.end() && r < old->second.rows && c < old->second.cols;
            const CellValue now = st.get_cell(col, row);
            const bool same = now == cell_of(res.at(r, c));
            if (nodes.contains({key.sheet, col, row}) || col >= kMaxSheetCols || row >= kMaxSheetRows ||
                (!own && !same && !std::holds_alternative<std::monostate>(now))) {
                clear_spill(wb, key);
                st.set_string(key.col, key.row, error_text(FormulaErr::Spill));
                return true;
            }
            changed = changed || !same;
        }
    }
    if (old != spills_.end() && (old->second.rows > res.rows || old->second.cols > res.cols)) {
        clear_spill(wb, key);
        changed = true;
    }
    for (size_t r = 0; r < res.rows; ++r) {
        for (size_t c = 0; c < res.cols; ++c) st.set_value(key.col + static_cast<uint32_t>(c), key.row + r, cell_of(res.at(r, c)));
    }
    spills_[key] = {res.rows, res.cols};
    return changed;
}

void WorkbookCalculator::recalculate(WorkbookStore& wb, const FormulaMap& formulas, const BriansDBDriver* sql) {
    std::map<FormulaKey, FormulaNodePtr> nodes;
    std::unordered_map<std::string, FormulaNodePtr> still_used;
    for (const auto& [text_key, formula] : formulas) {
        const auto key = FormulaKey::parse(text_key);
        if (!key || key->sheet >= wb.sheet_count()) continue;
        const auto cached = parsed_.find(formula);
        const FormulaNodePtr node = cached != parsed_.end() ? cached->second : FormulaEngine::parse(formula);
        still_used[formula] = node;
        nodes[*key] = node;
    }
    parsed_ = std::move(still_used);

    // Formula cells by sheet and column, to find the ones inside a range quickly
    std::map<std::pair<size_t, uint32_t>, std::vector<size_t>> index;
    std::vector<FormulaKey> keys;
    std::map<FormulaKey, size_t> id_of;
    for (const auto& [k, node] : nodes) {
        index[{k.sheet, k.col}].push_back(k.row); // Map order keeps rows ascending
        id_of[k] = keys.size();
        keys.push_back(k);
    }

    std::vector<std::vector<size_t>> dependents(keys.size());
    std::vector<size_t> waiting(keys.size(), 0);
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto& node = nodes[keys[i]];
        if (!node) continue;
        std::vector<FormulaRange> ranges;
        FormulaEngine::collect_ranges(*node, ranges);
        for (const auto& r : ranges) {
            const auto sheet = r.sheet.empty() ? std::optional<size_t>(keys[i].sheet) : wb.find_sheet(r.sheet);
            if (!sheet) continue;
            for (auto it = index.lower_bound({*sheet, r.c0}); it != index.end() && it->first <= std::make_pair(*sheet, r.c1); ++it) {
                const auto& rows = it->second;
                for (auto row = std::lower_bound(rows.begin(), rows.end(), r.r0); row != rows.end() && *row <= r.r1; ++row) {
                    dependents[id_of[{*sheet, it->first.second, *row}]].push_back(i);
                    ++waiting[i];
                }
            }
        }
    }

    std::vector<size_t> order;
    for (size_t i = 0; i < keys.size(); ++i) if (waiting[i] == 0) order.push_back(i);
    for (size_t head = 0; head < order.size(); ++head) {
        for (size_t d : dependents[order[head]]) if (--waiting[d] == 0) order.push_back(d);
    }
    for (size_t i = 0; i < keys.size(); ++i) {
        if (waiting[i] == 0) continue;
        clear_spill(wb, keys[i]);
        wb.sheet_at(keys[i].sheet).store.set_string(keys[i].col, keys[i].row, error_text(FormulaErr::Cycle));
    }

    // Overflow cells are not in the graph, so run again when one of them changed
    for (int pass = 0; pass < 4; ++pass) {
        bool spill_changed = false;
        for (size_t i : order) {
            const FormulaKey& k = keys[i];
            const auto& node = nodes[k];
            const FormulaContext ctx{&wb, k.sheet, k.col, k.row, sql};
            const FormulaArray res = node ? FormulaEngine::evaluate(*node, ctx) : FormulaArray(FormulaErr::Parse);
            spill_changed = write_result(wb, k, res, nodes) || spill_changed;
        }
        if (!spill_changed) break;
    }
}

} // namespace bos::sheets
