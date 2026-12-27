#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace bos::sheets {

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
        numeric_cols_[col].set(row, val);
    }

    [[nodiscard]] double sum_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.sum_range(r0, r1) : 0.0;
    }

private:
    std::unordered_map<uint32_t, NumericColumn> numeric_cols_;
};

} // namespace bos::sheets
