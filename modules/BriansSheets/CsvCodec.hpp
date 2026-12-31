#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class CsvCodec {
public:
    // Serializes a ColumnStore sheet into RFC-4180 CSV (delimiter=',') or TSV (delimiter='\t')
    [[nodiscard]] static std::string serialize_sheet(const ColumnStore& store, char delimiter = ',') {
        const auto [used_cols, used_rows] = store.used_extent();
        std::string out;
        for (size_t r = 0; r < used_rows; ++r) {
            for (uint32_t c = 0; c < used_cols; ++c) {
                if (c > 0) out.push_back(delimiter);
                const auto val = store.get_cell(c, r);
                if (std::holds_alternative<double>(val)) out += number_text(std::get<double>(val));
                else if (std::holds_alternative<std::string>(val)) out += escape_field(std::get<std::string>(val), delimiter);
            }
            out.push_back('\n');
        }
        return out;
    }

    // Shortest text that reads back as the same number
    [[nodiscard]] static std::string number_text(double v) {
        char buf[40];
        for (int digits : {15, 17}) {
            std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
            if (std::strtod(buf, nullptr) == v) break;
        }
        return buf;
    }

    // Numbers become numbers, except where that would lose something (007, 20-digit ids)
    static void load_grid(ColumnStore& store, const std::vector<std::vector<std::string>>& grid) {
        for (size_t r = 0; r < grid.size(); ++r) {
            for (uint32_t c = 0; c < grid[r].size(); ++c) {
                const std::string& field = grid[r][c];
                if (field.empty()) continue;
                if (const auto n = parse_plain_number(field)) store.set_number(c, r, *n);
                else store.set_string(c, r, field);
            }
        }
    }

    [[nodiscard]] static std::optional<double> parse_plain_number(const std::string& s) {
        size_t i = s[0] == '-' ? 1 : 0;
        const size_t digits = s.find_first_not_of("0123456789", i) == std::string::npos ? s.size() - i : s.find_first_not_of("0123456789", i) - i;
        if (digits == 0 && (i >= s.size() || s[i] != '.')) return std::nullopt;
        if (digits > 1 && s[i] == '0') return std::nullopt;                       // Leading zeros: a code, not a number
        if (digits > 15 && digits + i == s.size()) return std::nullopt;           // More digits than a double can hold
        char* end = nullptr;
        const double v = std::strtod(s.c_str(), &end);
        if (*end != '\0' || !std::isfinite(v) || s.find_first_of("xX") != std::string::npos) return std::nullopt;
        return v;
    }

    static bool write_file(const std::filesystem::path& filepath,
                           const ColumnStore& store,
                           char delimiter = ',') {
        std::ofstream out(filepath, std::ios::binary);
        if (!out) return false;
        const std::string payload = serialize_sheet(store, delimiter);
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        return out.good();
    }

    // Parses RFC-4180 CSV/TSV text into a 2D grid of raw cell strings
    [[nodiscard]] static std::vector<std::vector<std::string>> parse_grid(std::string_view text,
                                                                          char delimiter = ',') {
        std::vector<std::vector<std::string>> rows;
        std::vector<std::string> cur_row;
        std::string field;
        bool in_quotes = false;

        for (size_t i = 0; i < text.size(); ++i) {
            const char ch = text[i];
            if (in_quotes) {
                if (ch == '"') {
                    if (i + 1 < text.size() && text[i + 1] == '"') {
                        field.push_back('"');
                        ++i;
                    } else {
                        in_quotes = false;
                    }
                } else {
                    field.push_back(ch);
                }
            } else {
                if (ch == '"') {
                    in_quotes = true;
                } else if (ch == delimiter) {
                    cur_row.push_back(std::move(field));
                    field.clear();
                } else if (ch == '\r') {
                    // Ignore CR before LF
                } else if (ch == '\n') {
                    cur_row.push_back(std::move(field));
                    field.clear();
                    rows.push_back(std::move(cur_row));
                    cur_row.clear();
                } else {
                    field.push_back(ch);
                }
            }
        }

        if (!field.empty() || !cur_row.empty()) {
            cur_row.push_back(std::move(field));
            rows.push_back(std::move(cur_row));
        }
        return rows;
    }

    static bool read_file_grid(const std::filesystem::path& filepath,
                               std::vector<std::vector<std::string>>& out_grid,
                               char delimiter = ',') {
        std::ifstream in(filepath, std::ios::binary);
        if (!in) return false;
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (content.starts_with("\xEF\xBB\xBF")) content.erase(0, 3); // Byte order mark, as Excel writes it
        out_grid = parse_grid(content, delimiter);
        return true;
    }

private:
    [[nodiscard]] static std::string escape_field(std::string_view sv, char delimiter) {
        bool needs_quotes = false;
        for (char c : sv) {
            if (c == delimiter || c == '"' || c == '\n' || c == '\r') {
                needs_quotes = true;
                break;
            }
        }
        if (!needs_quotes) return std::string(sv);

        std::string out;
        out.reserve(sv.size() + 4);
        out.push_back('"');
        for (char c : sv) {
            if (c == '"') out.push_back('"');
            out.push_back(c);
        }
        out.push_back('"');
        return out;
    }
};

} // namespace bos::sheets
