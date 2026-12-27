#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace bos::sheets {

using CellValue = std::variant<std::monostate, double, std::string>;

struct alignas(64) NumericColumn {
    std::vector<double> values;
    std::vector<uint64_t> presence_mask;

    void set(size_t row, double val) {
        if (row >= values.size()) {
            values.resize(row + 1, 0.0);
            presence_mask.resize((row / 64) + 1, 0ULL);
        }
        values[row] = val;
        presence_mask[row / 64] |= (1ULL << (row % 64));
    }

    [[nodiscard]] bool has(size_t row) const noexcept {
        if (row >= values.size()) return false;
        return (presence_mask[row / 64] & (1ULL << (row % 64))) != 0ULL;
    }

    [[nodiscard]] double sum_range(size_t start_row, size_t end_row) const noexcept {
        if (values.empty() || start_row >= values.size()) return 0.0;
        const size_t clamped_end = std::min(end_row, values.size() - 1);
        return std::accumulate(values.begin() + static_cast<ptrdiff_t>(start_row),
                               values.begin() + static_cast<ptrdiff_t>(clamped_end + 1), 0.0);
    }
};

class ColumnStore {
public:
    void set_number(uint32_t col, size_t row, double val) {
        string_cols_[col].erase(row);
        numeric_cols_[col].set(row, val);
    }

    void set_string(uint32_t col, size_t row, std::string val) {
        string_cols_[col][row] = std::move(val);
    }

    [[nodiscard]] bool is_occupied(uint32_t col, size_t row) const {
        auto sit = string_cols_.find(col);
        if (sit != string_cols_.end() && sit->second.contains(row)) return true;
        auto nit = numeric_cols_.find(col);
        if (nit != numeric_cols_.end() && nit->second.has(row)) return true;
        return false;
    }

    [[nodiscard]] CellValue get_cell(uint32_t col, size_t row) const {
        auto sit = string_cols_.find(col);
        if (sit != string_cols_.end()) {
            auto row_it = sit->second.find(row);
            if (row_it != sit->second.end()) return row_it->second;
        }
        auto nit = numeric_cols_.find(col);
        if (nit != numeric_cols_.end() && nit->second.has(row)) {
            return nit->second.values[row];
        }
        return std::monostate{};
    }

    [[nodiscard]] double sum_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.sum_range(r0, r1) : 0.0;
    }

    void clear_cell(uint32_t col, size_t row) {
        auto sit = string_cols_.find(col);
        if (sit != string_cols_.end()) sit->second.erase(row);
        auto nit = numeric_cols_.find(col);
        if (nit != numeric_cols_.end() && row < nit->second.values.size()) {
            nit->second.values[row] = 0.0;
            nit->second.presence_mask[row / 64] &= ~(1ULL << (row % 64));
        }
    }

private:
    std::unordered_map<uint32_t, NumericColumn> numeric_cols_;
    std::unordered_map<uint32_t, std::unordered_map<size_t, std::string>> string_cols_;
};

} // namespace bos::sheets
