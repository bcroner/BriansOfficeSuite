#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

class CsvCodec {
public:
    // Serializes a ColumnStore sheet into RFC-4180 CSV (delimiter=',') or TSV (delimiter='\t')
    [[nodiscard]] static std::string serialize_sheet(const ColumnStore& store,
                                                     char delimiter = ',',
                                                     uint32_t max_cols = 64,
                                                     size_t max_rows = 1024) {
        uint32_t used_cols = 0;
        size_t used_rows = 0;

        for (size_t r = 0; r < max_rows; ++r) {
            for (uint32_t c = 0; c < max_cols; ++c) {
                if (!std::holds_alternative<std::monostate>(store.get_cell(c, r))) {
                    used_cols = std::max(used_cols, c + 1);
                    used_rows = std::max(used_rows, r + 1);
                }
            }
        }

        std::ostringstream out;
        for (size_t r = 0; r < used_rows; ++r) {
            for (uint32_t c = 0; c < used_cols; ++c) {
                if (c > 0) out << delimiter;
                const auto val = store.get_cell(c, r);
                if (std::holds_alternative<double>(val)) {
                    std::ostringstream num_ss;
                    num_ss << std::get<double>(val);
                    out << num_ss.str();
                } else if (std::holds_alternative<std::string>(val)) {
                    out << escape_field(std::get<std::string>(val), delimiter);
                }
            }
            out << '\n';
        }
        return out.str();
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
