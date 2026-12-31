#include "MimeCodec.hpp"
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>

namespace bos::mail::mime {

namespace {
constexpr std::string_view kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
}

const std::array<const char*, 12> kMonths{"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
} // namespace

std::string base64_encode(std::span<const uint8_t> d, size_t line) {
    std::string out;
    out.reserve(d.size() * 4 / 3 + 8);
    size_t col = 0;
    for (size_t i = 0; i < d.size(); i += 3) {
        const uint32_t v = (static_cast<uint32_t>(d[i]) << 16) | (i + 1 < d.size() ? static_cast<uint32_t>(d[i + 1]) << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0U);
        out.push_back(kB64[v >> 18]);
        out.push_back(kB64[(v >> 12) & 63]);
        out.push_back(i + 1 < d.size() ? kB64[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < d.size() ? kB64[v & 63] : '=');
        col += 4;
        if (line != 0 && col >= line) { out += "\r\n"; col = 0; }
    }
    return out;
}

std::string base64_decode(std::string_view s) {
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        if (c == '=') break;
        const size_t v = kB64.find(c);
        if (v == std::string_view::npos) continue; // Line breaks and stray characters
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back(static_cast<char>((acc >> bits) & 0xFF)); }
    }
    return out;
}

std::string quoted_printable_encode(std::string_view s) {
    std::string out;
    size_t col = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') continue;
        if (c == '\n') { out += "\r\n"; col = 0; continue; }
        const bool line_end = i + 1 == s.size() || s[i + 1] == '\n' || s[i + 1] == '\r';
        const bool plain = (c >= 33 && c <= 126 && c != '=') || ((c == ' ' || c == '\t') && !line_end);
        if (col + (plain ? 1 : 3) > 75) { out += "=\r\n"; col = 0; }
        if (plain) { out.push_back(static_cast<char>(c)); ++col; }
        else { char b[4]; std::snprintf(b, sizeof(b), "=%02X", c); out += b; col += 3; }
    }
    return out;
}

std::string quoted_printable_decode(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '=') { out.push_back(s[i]); continue; }
        size_t j = i + 1;
        while (j < s.size() && (s[j] == ' ' || s[j] == '\t')) ++j;
        if (j < s.size() && s[j] == '\r') ++j;
        if (j < s.size() && s[j] == '\n') { i = j; continue; } // Soft line break
        if (i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out.push_back(static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2])));
            i += 2;
        } else if (i + 1 < s.size()) {
            out.push_back('=');
        }
    }
    return out;
}

std::string to_utf8(std::string bytes, std::string_view charset) {
    const std::string cs = lower(charset);
    if (cs != "iso-8859-1" && cs != "latin1" && cs != "windows-1252" && cs != "cp1252") return bytes;
    static constexpr std::array<uint16_t, 32> k1252{0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
                                                    0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
    std::string out;
    for (char ch : bytes) {
        const auto b = static_cast<unsigned char>(ch);
        append_utf8(out, b >= 0x80 && b < 0xA0 ? k1252[b - 0x80] : b);
    }
    return out;
}

std::string decode_header(std::string_view s) {
    std::string out;
    size_t i = 0;
    bool after_word = false;
    while (i < s.size()) {
        const size_t start = s.find("=?", i);
        const std::string_view gap = s.substr(i, start == std::string_view::npos ? std::string_view::npos : start - i);
        const size_t q1 = start == std::string_view::npos ? start : s.find('?', start + 2);
        const size_t q2 = q1 == std::string_view::npos ? q1 : s.find('?', q1 + 1);
        const size_t end = q2 == std::string_view::npos ? q2 : s.find("?=", q2 + 1);
        if (end == std::string_view::npos || q2 != q1 + 2) {
            if (start == std::string_view::npos) { out += gap; break; }
            out += gap;
            out += "=?";
            i = start + 2;
            after_word = false;
            continue;
        }
        // White space between two encoded words is not part of the text
        if (!(after_word && gap.find_first_not_of(" \t\r\n") == std::string_view::npos)) out += gap;
        std::string_view charset = s.substr(start + 2, q1 - start - 2);
        charset = charset.substr(0, charset.find('*'));
        std::string body(s.substr(q2 + 1, end - q2 - 1));
        if (std::toupper(static_cast<unsigned char>(s[q1 + 1])) == 'B') body = base64_decode(body);
        else {
            for (char& c : body) if (c == '_') c = ' ';
            body = quoted_printable_decode(body);
        }
        out += to_utf8(std::move(body), charset);
        i = end + 2;
        after_word = true;
    }
    return out;
}

std::string encode_header(std::string_view s) {
    std::string clean;
    bool ascii = true;
    for (char c : s) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20 || b == 0x7F) { clean.push_back(' '); continue; } // A line break here could add headers
        if (b >= 0x80) ascii = false;
        clean.push_back(c);
    }
    if (ascii) return clean;
    std::string out;
    size_t i = 0;
    while (i < clean.size()) { // Words of at most 75 characters, split between characters
        size_t n = std::min<size_t>(42, clean.size() - i);
        while (n > 1 && i + n < clean.size() && (static_cast<unsigned char>(clean[i + n]) & 0xC0U) == 0x80U) --n;
        const std::string_view part(clean.data() + i, n);
        if (!out.empty()) out += "\r\n ";
        out += "=?UTF-8?B?" + base64_encode({reinterpret_cast<const uint8_t*>(part.data()), part.size()}) + "?=";
        i += n;
    }
    return out;
}

std::optional<uint64_t> parse_date_ms(std::string_view raw) {
    std::string s(raw);
    if (const size_t comma = s.find(','); comma != std::string::npos) s.erase(0, comma + 1);
    int d = 0, y = 0, hh = 0, mm = 0, ss = 0;
    char mon[4] = {}, zone[8] = {};
    if (std::sscanf(s.c_str(), " %2d %3s %4d %2d:%2d:%2d %7s", &d, mon, &y, &hh, &mm, &ss, zone) < 6) {
        ss = 0;
        if (std::sscanf(s.c_str(), " %2d %3s %4d %2d:%2d %7s", &d, mon, &y, &hh, &mm, zone) < 5) return std::nullopt;
    }
    int month = 0;
    for (size_t i = 0; i < kMonths.size(); ++i) if (lower(mon) == lower(kMonths[i])) month = static_cast<int>(i) + 1;
    if (y < 50) y += 2000; else if (y < 100) y += 1900;
    using namespace std::chrono;
    const year_month_day ymd = year{y} / month / d;
    if (month == 0 || !ymd.ok() || y < 1970 || hh > 23 || mm > 59 || ss > 60 || hh < 0 || mm < 0 || ss < 0) return std::nullopt;
    int offset = 0;
    if ((zone[0] == '+' || zone[0] == '-') && std::string_view(zone).size() >= 5) {
        int z = 0;
        if (std::sscanf(zone + 1, "%4d", &z) == 1) offset = (z / 100 * 60 + z % 100) * (zone[0] == '-' ? -1 : 1);
    } else {
        const std::string_view z(zone);
        if (z == "EST") offset = -300; else if (z == "EDT") offset = -240; else if (z == "CST") offset = -360; else if (z == "CDT") offset = -300;
        else if (z == "MST") offset = -420; else if (z == "MDT") offset = -360; else if (z == "PST") offset = -480; else if (z == "PDT") offset = -420;
    }
    const auto t = sys_days{ymd} + hours{hh} + minutes{mm} + seconds{ss} - minutes{offset};
    const auto ms = duration_cast<milliseconds>(t.time_since_epoch()).count();
    return ms < 0 ? std::nullopt : std::optional(static_cast<uint64_t>(ms));
}

std::string format_date(uint64_t ms) {
    using namespace std::chrono;
    const sys_time<milliseconds> t{milliseconds{ms}};
    const auto day = floor<days>(t);
    const year_month_day ymd{day};
    const hh_mm_ss tod{floor<seconds>(t - day)};
    static const char* kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s, %02u %s %04d %02d:%02d:%02d +0000", kDays[weekday{day}.c_encoding()], static_cast<unsigned>(ymd.day()),
                  kMonths[static_cast<unsigned>(ymd.month()) - 1], static_cast<int>(ymd.year()), static_cast<int>(tod.hours().count()),
                  static_cast<int>(tod.minutes().count()), static_cast<int>(tod.seconds().count()));
    return buf;
}

std::vector<std::string> addresses(std::string_view list) {
    std::vector<std::string> out;
    std::string entry;
    const auto flush = [&] {
        std::string a = entry;
        if (const size_t lt = a.rfind('<'); lt != std::string::npos) {
            const size_t gt = a.find('>', lt);
            a = gt == std::string::npos ? std::string() : a.substr(lt + 1, gt - lt - 1);
        }
        const size_t b = a.find_first_not_of(" \t\r\n"), e = a.find_last_not_of(" \t\r\n");
        a = b == std::string::npos ? std::string() : a.substr(b, e - b + 1);
        const size_t at = a.rfind('@');
        const bool clean = a.find_first_of(" \t\r\n<>\",;") == std::string::npos;
        if (clean && at != std::string::npos && at > 0 && at + 1 < a.size()) out.push_back(a);
        entry.clear();
    };
    bool quoted = false;
    for (char c : list) {
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == ',' || c == ';')) { flush(); continue; }
        entry.push_back(c);
    }
    flush();
    return out;
}

} // namespace bos::mail::mime
