#pragma once
#include "ColumnStore.hpp"
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::sheets {

struct ParsedSQLFormula {
    std::string query;
    std::string db_path;
};

struct SpillRegion {
    uint32_t anchor_col{0};
    size_t anchor_row{0};
    uint32_t cols{0};
    size_t rows{0};
};

struct SQLResultTable {
    std::vector<std::string> headers;
    std::vector<std::vector<CellValue>> rows;
};

class SQLCellBridge {
public:
    // Parses: =SQL("SELECT col1, col2 FROM table", "optional.bdb")
    [[nodiscard]] static std::optional<ParsedSQLFormula> parse_formula(std::string_view input) {
        while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front()))) input.remove_prefix(1);
        while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back()))) input.remove_suffix(1);

        if (input.size() < 7 || input[0] != '=') return std::nullopt;
        if (std::toupper(static_cast<unsigned char>(input[1])) != 'S' ||
            std::toupper(static_cast<unsigned char>(input[2])) != 'Q' ||
            std::toupper(static_cast<unsigned char>(input[3])) != 'L') {
            return std::nullopt;
        }

        size_t open_paren = input.find('(', 4);
        size_t close_paren = input.rfind(')');
        if (open_paren == std::string_view::npos || close_paren == std::string_view::npos || close_paren <= open_paren) {
            return std::nullopt;
        }

        std::string_view args = input.substr(open_paren + 1, close_paren - open_paren - 1);
        std::vector<std::string> literals;
        bool in_quotes = false;
        std::string current;
        for (size_t i = 0; i < args.size(); ++i) {
            char c = args[i];
            if (c == '"') {
                if (in_quotes && i + 1 < args.size() && args[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    in_quotes = !in_quotes;
                    if (!in_quotes) {
                        literals.push_back(current);
                        current.clear();
                    }
                }
            } else if (in_quotes) {
                current.push_back(c);
            }
        }

        if (literals.empty() || literals[0].empty()) return std::nullopt;
        ParsedSQLFormula parsed;
        parsed.query = std::move(literals[0]);
        parsed.db_path = (literals.size() > 1) ? std::move(literals[1]) : "default.bdb";
        return parsed;
    }

    // Executes SQL against BriansDB (.bdb) and spills dynamic array into ColumnStore
    static bool evaluate_and_spill(ColumnStore& store,
                                   uint32_t anchor_col,
                                   size_t anchor_row,
                                   const SQLResultTable& result,
                                   SpillRegion& out_region) {
        const size_t total_rows = result.rows.size() + (result.headers.empty() ? 0 : 1);
        const uint32_t total_cols = static_cast<uint32_t>(result.headers.size());
        if (total_rows == 0 || total_cols == 0) return false;

        // Check for #SPILL! obstruction in target cells (excluding anchor cell)
        for (size_t r = 0; r < total_rows; ++r) {
            for (uint32_t c = 0; c < total_cols; ++c) {
                if (r == 0 && c == 0) continue;
                if (store.is_occupied(anchor_col + c, anchor_row + r)) {
                    store.set_string(anchor_col, anchor_row, "#SPILL!");
                    return false;
                }
            }
        }

        size_t write_row = anchor_row;
        if (!result.headers.empty()) {
            for (uint32_t c = 0; c < total_cols; ++c) {
                store.set_string(anchor_col + c, write_row, result.headers[c]);
            }
            ++write_row;
        }

        for (const auto& row : result.rows) {
            for (uint32_t c = 0; c < std::min<uint32_t>(total_cols, static_cast<uint32_t>(row.size())); ++c) {
                if (std::holds_alternative<double>(row[c])) {
                    store.set_number(anchor_col + c, write_row, std::get<double>(row[c]));
                } else if (std::holds_alternative<std::string>(row[c])) {
                    store.set_string(anchor_col + c, write_row, std::get<std::string>(row[c]));
                }
            }
            ++write_row;
        }

        out_region = SpillRegion{anchor_col, anchor_row, total_cols, total_rows};
        return true;
    }
};

} // namespace bos::sheets
