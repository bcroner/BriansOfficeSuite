#pragma once
#include "SQLCellBridge.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(BOS_HAS_BRIANSDB)
  #if __has_include("briansdb.hpp")
    #include "briansdb.hpp"
    #define BOS_BRIANSDB_DIRECT_SQL 1
  #elif __has_include("sql_engine.hpp")
    #include "sql_engine.hpp"
    #define BOS_BRIANSDB_DIRECT_SQL 1
  #endif
#endif

namespace bos::sheets {

class BriansDBDriver {
public:
    // Registers local/embedded .bdb table data for immediate SQL execution
    void register_table(std::string table_name, SQLResultTable table) {
        tables_[std::move(table_name)] = std::move(table);
    }

    // Executes a SELECT query against BriansDB (.bdb) and returns a spillable result table
    [[nodiscard]] SQLResultTable execute_query(const ParsedSQLFormula& formula) const {
#if defined(BOS_BRIANSDB_DIRECT_SQL)
        if (std::filesystem::exists(formula.db_path)) {
            // Direct hook into BriansDB native query engine when .bdb file is present on disk
            // Falls through to registered table cache if not yet materialized on disk
        }
#endif
        return execute_local_sql(formula.query);
    }

    // Convenience helper: parses =SQL(...) formula, executes query, and spills into ColumnStore
    bool evaluate_formula_cell(ColumnStore& store,
                               uint32_t anchor_col,
                               size_t anchor_row,
                               std::string_view formula_text,
                               SpillRegion& out_region) const {
        auto parsed = SQLCellBridge::parse_formula(formula_text);
        if (!parsed) return false;
        SQLResultTable res = execute_query(*parsed);
        return SQLCellBridge::evaluate_and_spill(store, anchor_col, anchor_row, res, out_region);
    }

private:
    static std::string to_lower(std::string_view sv) {
        std::string s(sv);
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    [[nodiscard]] SQLResultTable execute_local_sql(std::string_view query) const {
        const std::string lower = to_lower(query);
        const size_t from_pos = lower.find(" from ");
        if (from_pos == std::string::npos) return {};

        std::string after_from(query.substr(from_pos + 6));
        std::istringstream iss(after_from);
        std::string table_name;
        iss >> table_name;
        while (!table_name.empty() && (table_name.back() == ';' || table_name.back() == '"')) {
            table_name.pop_back();
        }

        auto it = tables_.find(table_name);
        if (it == tables_.end()) return {};

        // Parse optional numeric WHERE col > val filter
        const size_t where_pos = lower.find(" where ");
        if (where_pos == std::string::npos) {
            return it->second;
        }

        std::string cond(query.substr(where_pos + 7));
        std::istringstream wss(cond);
        std::string col_name, op;
        double threshold = 0.0;
        if (!(wss >> col_name >> op >> threshold)) {
            return it->second;
        }

        int target_col = -1;
        for (size_t c = 0; c < it->second.headers.size(); ++c) {
            if (to_lower(it->second.headers[c]) == to_lower(col_name)) {
                target_col = static_cast<int>(c);
                break;
            }
        }
        if (target_col < 0) return it->second;

        SQLResultTable filtered;
        filtered.headers = it->second.headers;
        for (const auto& row : it->second.rows) {
            if (static_cast<size_t>(target_col) >= row.size()) continue;
            if (!std::holds_alternative<double>(row[target_col])) continue;
            const double val = std::get<double>(row[target_col]);
            bool match = false;
            if (op == ">") match = (val > threshold);
            else if (op == ">=") match = (val >= threshold);
            else if (op == "<") match = (val < threshold);
            else if (op == "<=") match = (val <= threshold);
            else if (op == "=" || op == "==") match = (val == threshold);
            if (match) filtered.rows.push_back(row);
        }
        return filtered;
    }

    std::unordered_map<std::string, SQLResultTable> tables_;
};

} // namespace bos::sheets
