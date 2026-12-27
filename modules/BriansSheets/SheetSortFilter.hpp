#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

struct SortKey {
    uint32_t col{0};
    bool ascending{true};
};

struct AutoFilterRule {
    uint32_t col{0};
    std::string query;
};

class SheetSortFilterEngine {
public:
    // Sorts rows in-place across [start_row, end_row] using multi-column SortKeys (primary, secondary, ...)
    static void sort_range(ColumnStore& store,
                           const std::vector<SortKey>& keys,
                           size_t start_row = 1,
                           uint32_t max_cols = 64,
                           size_t max_rows = 1024) {
        if (keys.empty()) return;

        uint32_t used_cols = 0;
        size_t last_populated_row = 0;
        bool any_row = false;

        for (size_t r = start_row; r < max_rows; ++r) {
            bool row_has_data = false;
            for (uint32_t c = 0; c < max_cols; ++c) {
                if (!std::holds_alternative<std::monostate>(store.get_cell(c, r))) {
                    used_cols = std::max(used_cols, c + 1);
                    row_has_data = true;
                }
            }
            if (row_has_data) {
                last_populated_row = r;
                any_row = true;
            }
        }
        if (!any_row || last_populated_row <= start_row) return;

        for (const auto& k : keys) {
            used_cols = std::max(used_cols, k.col + 1);
        }

        std::vector<std::vector<CellValue>> matrix;
        matrix.reserve(last_populated_row - start_row + 1);
        for (size_t r = start_row; r <= last_populated_row; ++r) {
            std::vector<CellValue> row_vals(used_cols);
            for (uint32_t c = 0; c < used_cols; ++c) {
                row_vals[c] = store.get_cell(c, r);
            }
            matrix.push_back(std::move(row_vals));
        }

        std::stable_sort(matrix.begin(), matrix.end(), [&](const auto& a, const auto& b) {
            for (const auto& k : keys) {
                const CellValue& va = (k.col < a.size()) ? a[k.col] : CellValue{std::monostate{}};
                const CellValue& vb = (k.col < b.size()) ? b[k.col] : CellValue{std::monostate{}};
                const int cmp = compare_cells(va, vb);
                if (cmp != 0) {
                    return k.ascending ? (cmp < 0) : (cmp > 0);
                }
            }
            return false;
        });

        // Write sorted rows back into ColumnStore
        ColumnStore rebuilt;
        for (size_t r = 0; r < start_row; ++r) {
            for (uint32_t c = 0; c < used_cols; ++c) {
                write_cell(rebuilt, c, r, store.get_cell(c, r));
            }
        }
        for (size_t idx = 0; idx < matrix.size(); ++idx) {
            const size_t dst_row = start_row + idx;
            for (uint32_t c = 0; c < used_cols; ++c) {
                write_cell(rebuilt, c, dst_row, matrix[idx][c]);
            }
        }
        store = std::move(rebuilt);
    }

    // Returns the list of row indices matching all active AutoFilterRules (row 0 header is always kept)
    [[nodiscard]] static std::vector<size_t> filter_visible_rows(
        const ColumnStore& store,
        const std::vector<AutoFilterRule>& rules,
        size_t total_rows = 64,
        bool preserve_header = true) {
        std::vector<size_t> visible;
        visible.reserve(total_rows);

        for (size_t r = 0; r < total_rows; ++r) {
            if (preserve_header && r == 0) {
                visible.push_back(0);
                continue;
            }
            bool matches_all = true;
            for (const auto& rule : rules) {
                if (rule.query.empty()) continue;
                const std::string cell_txt = to_lower(cell_to_string(store.get_cell(rule.col, r)));
                const std::string q_low = to_lower(rule.query);
                if (cell_txt.find(q_low) == std::string::npos) {
                    matches_all = false;
                    break;
                }
            }
            if (matches_all) visible.push_back(r);
        }
        return visible;
    }

private:
    static void write_cell(ColumnStore& dst, uint32_t c, size_t r, const CellValue& v) {
        if (std::holds_alternative<double>(v)) {
            dst.set_number(c, r, std::get<double>(v));
        } else if (std::holds_alternative<std::string>(v)) {
            dst.set_string(c, r, std::get<std::string>(v));
        }
    }

    [[nodiscard]] static std::string to_lower(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }

    [[nodiscard]] static std::string cell_to_string(const CellValue& v) {
        if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
        if (std::holds_alternative<double>(v)) return std::to_string(std::get<double>(v));
        return {};
    }

    [[nodiscard]] static int compare_cells(const CellValue& a, const CellValue& b) {
        const bool a_empty = std::holds_alternative<std::monostate>(a);
        const bool b_empty = std::holds_alternative<std::monostate>(b);
        if (a_empty && b_empty) return 0;
        if (a_empty) return 1;  // Empty cells sort last
        if (b_empty) return -1;

        if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
            const double da = std::get<double>(a);
            const double db = std::get<double>(b);
            if (std::abs(da - db) < 1e-12) return 0;
            return (da < db) ? -1 : 1;
        }

        const std::string sa = to_lower(cell_to_string(a));
        const std::string sb = to_lower(cell_to_string(b));
        if (sa == sb) return 0;
        return (sa < sb) ? -1 : 1;
    }
};

} // namespace bos::sheets
