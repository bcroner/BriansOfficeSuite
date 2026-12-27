#pragma once
#include "ColumnStore.hpp"
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace bos::sheets {

struct ImportStats {
    size_t rows_imported{0};
    uint32_t cols_imported{0};
    bool success{false};
};

class SheetImporter {
public:
    // Streams RFC 4180 CSV directly into ColumnStore without intermediate DOM allocation
    static ImportStats import_csv_stream(ColumnStore& store,
                                         std::istream& in,
                                         char delimiter = ',',
                                         size_t start_row = 0,
                                         uint32_t start_col = 0) {
        ImportStats stats{};
        std::string line;
        size_t row = start_row;

        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            uint32_t col = start_col;
            std::string field;
            bool in_quotes = false;

            auto commit_field = [&]() {
                if (!field.empty()) {
                    char* end_ptr = nullptr;
                    const double num = std::strtod(field.c_str(), &end_ptr);
                    if (end_ptr != field.c_str() && *end_ptr == '\0') {
                        store.set_number(col, row, num);
                    } else {
                        store.set_string(col, row, field);
                    }
                }
                field.clear();
                ++col;
            };

            for (size_t i = 0; i < line.size(); ++i) {
                char c = line[i];
                if (c == '"') {
                    if (in_quotes && i + 1 < line.size() && line[i + 1] == '"') {
                        field.push_back('"');
                        ++i;
                    } else {
                        in_quotes = !in_quotes;
                    }
                } else if (c == delimiter && !in_quotes) {
                    commit_field();
                } else {
                    field.push_back(c);
                }
            }
            commit_field();

            stats.cols_imported = std::max(stats.cols_imported, col - start_col);
            ++row;
            ++stats.rows_imported;
        }

        stats.success = true;
        return stats;
    }

    static ImportStats import_csv_file(ColumnStore& store, const std::filesystem::path& path) {
        std::ifstream file(path);
        if (!file) return ImportStats{};
        return import_csv_stream(store, file);
    }

    // Streams OpenXML worksheet XML (<row><c t="s|n"><v>...</v></c></row>) directly into ColumnStore
    static ImportStats import_xlsx_worksheet_xml(ColumnStore& store,
                                                 std::string_view sheet_xml,
                                                 const std::vector<std::string>& shared_strings = {}) {
        ImportStats stats{};
        size_t pos = 0;
        size_t row_idx = 0;

        while ((pos = sheet_xml.find("<row", pos)) != std::string_view::npos) {
            size_t row_end = sheet_xml.find("</row>", pos);
            if (row_end == std::string_view::npos) break;
            std::string_view row_slice = sheet_xml.substr(pos, row_end - pos);

            size_t c_pos = 0;
            uint32_t col_idx = 0;
            while ((c_pos = row_slice.find("<c", c_pos)) != std::string_view::npos) {
                size_t c_end = row_slice.find("</c>", c_pos);
                if (c_end == std::string_view::npos) break;
                std::string_view cell_slice = row_slice.substr(c_pos, c_end - c_pos);

                const bool is_shared_str = (cell_slice.find("t=\"s\"") != std::string_view::npos);
                const bool is_inline_str = (cell_slice.find("t=\"inlineStr\"") != std::string_view::npos);

                size_t v_start = cell_slice.find("<v>");
                size_t v_end = cell_slice.find("</v>");
                if (v_start != std::string_view::npos && v_end != std::string_view::npos && v_end > v_start + 3) {
                    std::string val_str(cell_slice.substr(v_start + 3, v_end - (v_start + 3)));
                    if (is_shared_str) {
                        size_t ss_idx = static_cast<size_t>(std::strtoull(val_str.c_str(), nullptr, 10));
                        if (ss_idx < shared_strings.size()) {
                            store.set_string(col_idx, row_idx, shared_strings[ss_idx]);
                        }
                    } else if (is_inline_str) {
                        store.set_string(col_idx, row_idx, std::move(val_str));
                    } else {
                        char* end_ptr = nullptr;
                        double num = std::strtod(val_str.c_str(), &end_ptr);
                        if (end_ptr != val_str.c_str() && *end_ptr == '\0') {
                            store.set_number(col_idx, row_idx, num);
                        } else {
                            store.set_string(col_idx, row_idx, std::move(val_str));
                        }
                    }
                }
                ++col_idx;
                c_pos = c_end + 4;
            }

            stats.cols_imported = std::max(stats.cols_imported, col_idx);
            ++row_idx;
            ++stats.rows_imported;
            pos = row_end + 6;
        }

        stats.success = (stats.rows_imported > 0);
        return stats;
    }
};

} // namespace bos::sheets
