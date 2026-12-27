#include "LookupFunctions.hpp"
#pragma once
#include "ColumnStore.hpp"
#include "BriansDBDriver.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace bos::sheets {

struct CellCoord {
    uint32_t col{0};
    size_t row{0};
};

struct CellRange {
    CellCoord start;
    CellCoord end;
};

class FormulaEvaluator {
public:
    // Parses A1-style address (e.g., "B12" -> col 1, row 11)
    [[nodiscard]] static std::optional<CellCoord> parse_cell_coord(std::string_view token) {
        while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) token.remove_prefix(1);
        while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) token.remove_suffix(1);
        if (token.size() < 2) return std::nullopt;

        size_t i = 0;
        uint32_t col = 0;
        while (i < token.size() && std::isalpha(static_cast<unsigned char>(token[i]))) {
            const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(token[i])));
            col = col * 26 + static_cast<uint32_t>(upper - 'A' + 1);
            ++i;
        }
        if (col == 0 || i >= token.size()) return std::nullopt;

        size_t row = 0;
        while (i < token.size() && std::isdigit(static_cast<unsigned char>(token[i]))) {
            row = row * 10 + static_cast<size_t>(token[i] - '0');
            ++i;
        }
        if (row == 0 || i != token.size()) return std::nullopt;

        return CellCoord{col - 1, row - 1};
    }

    // Parses A1:B10 range
    [[nodiscard]] static std::optional<CellRange> parse_range(std::string_view token) {
        const size_t colon = token.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        auto c1 = parse_cell_coord(token.substr(0, colon));
        auto c2 = parse_cell_coord(token.substr(colon + 1));
        if (!c1 || !c2) return std::nullopt;
        return CellRange{
            CellCoord{std::min(c1->col, c2->col), std::min(c1->row, c2->row)},
            CellCoord{std::max(c1->col, c2->col), std::max(c1->row, c2->row)}
        };
    }

    // Evaluates =SUM(...), =AVERAGE(...), =STDEV(...), =CORREL(r1,r2), =LINEST(ry,rx), or =SQL(...)
    static bool evaluate_into_cell(ColumnStore& store,
                                   uint32_t target_col,
                                   size_t target_row,
                                   std::string_view formula,
                                   const BriansDBDriver* sql_driver = nullptr) {
        while (!formula.empty() && std::isspace(static_cast<unsigned char>(formula.front()))) formula.remove_prefix(1);
        while (!formula.empty() && std::isspace(static_cast<unsigned char>(formula.back()))) formula.remove_suffix(1);
        if (formula.size() < 4 || formula[0] != '=') return false;

        const size_t open_p = formula.find('(');
        const size_t close_p = formula.rfind(')');
        if (open_p == std::string_view::npos || close_p == std::string_view::npos || close_p <= open_p) {
            return false;
        }

        std::string func_name(formula.substr(1, open_p - 1));
        std::transform(func_name.begin(), func_name.end(), func_name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

        std::string_view args = formula.substr(open_p + 1, close_p - open_p - 1);

        if (func_name == "SQL" && sql_driver != nullptr) {
            SpillRegion spill{};
            return sql_driver->evaluate_formula_cell(store, target_col, target_row, formula, spill);
        }

        if (func_name == "SUM" || func_name == "AVERAGE" || func_name == "STDEV") {
            auto rng = parse_range(args);
            if (!rng) return false;
            double result = 0.0;
            if (func_name == "SUM") {
                result = store.sum_column(rng->start.col, rng->start.row, rng->end.row);
            } else if (func_name == "AVERAGE") {
                result = store.average_column(rng->start.col, rng->start.row, rng->end.row);
            } else {
                result = store.stdev_column(rng->start.col, rng->start.row, rng->end.row);
            }
            store.set_number(target_col, target_row, result);
            return true;
        }

        if (func_name == "CORREL" || func_name == "LINEST") {
            const size_t comma = args.find(',');
            if (comma == std::string_view::npos) return false;
            auto r1 = parse_range(args.substr(0, comma));
            auto r2 = parse_range(args.substr(comma + 1));
            if (!r1 || !r2) return false;

            if (func_name == "CORREL") {
                const double r = store.correl_columns(r1->start.col, r2->start.col, r1->start.row, r1->end.row);
                store.set_number(target_col, target_row, r);
                return true;
            } else {
                // LINEST(known_y, known_x) spills [slope, intercept, r_squared] across 3 columns
                auto reg = store.linest_columns(r1->start.col, r2->start.col, r1->start.row, r1->end.row);
                store.set_number(target_col, target_row, reg.slope);
                store.set_number(target_col + 1, target_row, reg.intercept);
                store.set_number(target_col + 2, target_row, reg.r_squared);
                return true;
            }
        }

        return false;
    }
};

} // namespace bos::sheets
