#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
    // Row numbers of [start_row, end_row] in sorted order (primary key first). The
    // caller moves the rows, because formulas and formats have to move with them.
    [[nodiscard]] static std::vector<size_t> sorted_rows(const ColumnStore& store, const std::vector<SortKey>& keys, size_t start_row, size_t end_row) {
        std::vector<size_t> order;
        for (size_t r = start_row; r <= end_row; ++r) order.push_back(r);
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            for (const auto& k : keys) {
                const CellValue va = store.get_cell(k.col, a), vb = store.get_cell(k.col, b);
                const bool ea = std::holds_alternative<std::monostate>(va), eb = std::holds_alternative<std::monostate>(vb);
                if (ea || eb) { if (ea != eb) return eb; continue; } // Empty cells last, whichever direction
                const int cmp = compare_cells(va, vb);
                if (cmp != 0) return k.ascending ? cmp < 0 : cmp > 0;
            }
            return false;
        });
        return order;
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
    [[nodiscard]] static std::string to_lower(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }

    [[nodiscard]] static std::string cell_to_string(const CellValue& v) {
        if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
        if (std::holds_alternative<double>(v)) { char buf[40]; std::snprintf(buf, sizeof(buf), "%.15g", std::get<double>(v)); return buf; }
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

        // Numbers sort before text
        if (a.index() != b.index()) return a.index() < b.index() ? -1 : 1;
        const std::string sa = to_lower(cell_to_string(a));
        const std::string sb = to_lower(cell_to_string(b));
        if (sa == sb) return 0;
        return (sa < sb) ? -1 : 1;
    }
};

} // namespace bos::sheets
