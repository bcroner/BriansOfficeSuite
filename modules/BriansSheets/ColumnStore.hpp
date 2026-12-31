#pragma once
#include <algorithm>
#include <bitset>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#if defined(__ARM_NEON) || defined(__aarch64__)
  #include <arm_neon.h>
  #define BOS_SIMD_NEON 1
#elif defined(__AVX2__)
  #include <immintrin.h>
  #define BOS_SIMD_AVX2 1
#endif

namespace bos::sheets {

using CellValue = std::variant<std::monostate, double, std::string>;

// Sheet bounds (same limits as .xlsx). Writes outside them are ignored so that a
// corrupt file or a mistyped address cannot make a column allocate gigabytes.
inline constexpr size_t kMaxSheetRows = 1048576;
inline constexpr uint32_t kMaxSheetCols = 16384;

struct alignas(64) NumericColumn {
    std::vector<double> values;
    std::vector<std::bitset<64>> presence_mask;

    void set(size_t row, double val) {
        if (row >= values.size()) {
            values.resize(row + 1, 0.0);
            presence_mask.resize((row / 64) + 1);
        }
        values[row] = val;
        presence_mask.at(row / 64).set(row % 64, true);
    }

    [[nodiscard]] bool has(size_t row) const noexcept {
        if (row >= values.size()) return false;
        return presence_mask[row / 64].test(row % 64);
    }

    [[nodiscard]] double sum_range(size_t start_row, size_t end_row) const noexcept {
        if (values.empty() || start_row >= values.size()) return 0.0;
        const size_t clamped_end = std::min(end_row, values.size() - 1);
        const size_t count = clamped_end - start_row + 1;
        const double* ptr = values.data() + start_row;

        size_t i = 0;
        double total = 0.0;

#if defined(BOS_SIMD_NEON)
        float64x2_t vsum = vdupq_n_f64(0.0);
        for (; i + 2 <= count; i += 2) {
            vsum = vaddq_f64(vsum, vld1q_f64(ptr + i));
        }
        total = vaddvq_f64(vsum);
#elif defined(BOS_SIMD_AVX2)
        __m256d vsum = _mm256_setzero_pd();
        for (; i + 4 <= count; i += 4) {
            vsum = _mm256_add_pd(vsum, _mm256_loadu_pd(ptr + i));
        }
        alignas(32) double lanes[4];
        _mm256_store_pd(lanes, vsum);
        total = lanes[0] + lanes[1] + lanes[2] + lanes[3];
#endif

        for (; i < count; ++i) {
            total += ptr[i];
        }
        return total;
    }

    // Number of populated cells in [start_row, end_row]; blanks are stored as 0.0
    [[nodiscard]] size_t count_range(size_t start_row, size_t end_row) const noexcept {
        size_t n = 0;
        for (size_t r = start_row; r <= end_row && r < values.size(); ++r) n += has(r) ? 1U : 0U;
        return n;
    }

    [[nodiscard]] double average_range(size_t start_row, size_t end_row) const noexcept {
        const size_t count = count_range(start_row, end_row);
        return count == 0 ? 0.0 : sum_range(start_row, end_row) / static_cast<double>(count);
    }

    [[nodiscard]] double stdev_range(size_t start_row, size_t end_row) const noexcept {
        if (values.empty() || start_row >= values.size()) return 0.0;
        const size_t clamped_end = std::min(end_row, values.size() - 1);
        const size_t count = clamped_end - start_row + 1;
        const size_t populated = count_range(start_row, clamped_end);
        if (populated < 2) return 0.0;

        const double mean = average_range(start_row, clamped_end);
        const double* ptr = values.data() + start_row;
        size_t i = 0;
        double sq_diff_sum = 0.0;

        if (populated != count) { // Blanks inside the range: skip them one by one
            for (size_t r = start_row; r <= clamped_end; ++r) {
                if (has(r)) sq_diff_sum += (values[r] - mean) * (values[r] - mean);
            }
            return std::sqrt(sq_diff_sum / static_cast<double>(populated - 1));
        }

#if defined(BOS_SIMD_NEON)
        const float64x2_t vmean = vdupq_n_f64(mean);
        float64x2_t vacc = vdupq_n_f64(0.0);
        for (; i + 2 <= count; i += 2) {
            float64x2_t diff = vsubq_f64(vld1q_f64(ptr + i), vmean);
            vacc = vfmaq_f64(vacc, diff, diff);
        }
        sq_diff_sum = vaddvq_f64(vacc);
#elif defined(BOS_SIMD_AVX2)
        const __m256d vmean = _mm256_set1_pd(mean);
        __m256d vacc = _mm256_setzero_pd();
        for (; i + 4 <= count; i += 4) {
            __m256d diff = _mm256_sub_pd(_mm256_loadu_pd(ptr + i), vmean);
            vacc = _mm256_fmadd_pd(diff, diff, vacc);
        }
        alignas(32) double lanes[4];
        _mm256_store_pd(lanes, vacc);
        sq_diff_sum = lanes[0] + lanes[1] + lanes[2] + lanes[3];
#endif

        for (; i < count; ++i) {
            const double d = ptr[i] - mean;
            sq_diff_sum += d * d;
        }
        return std::sqrt(sq_diff_sum / static_cast<double>(count - 1));
    }
};

class ColumnStore {
public:
    void set_number(uint32_t col, size_t row, double val) {
        if (col >= kMaxSheetCols || row >= kMaxSheetRows) return;
        if (auto it = string_cols_.find(col); it != string_cols_.end()) it->second.erase(row);
        numeric_cols_[col].set(row, val);
    }

    void set_string(uint32_t col, size_t row, std::string val) {
        if (col >= kMaxSheetCols || row >= kMaxSheetRows) return;
        clear_numeric(col, row); // otherwise SUM would still see the old number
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

    [[nodiscard]] bool has_text(uint32_t col) const {
        auto it = string_cols_.find(col);
        return it != string_cols_.end() && !it->second.empty();
    }

    [[nodiscard]] double average_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.average_range(r0, r1) : 0.0;
    }

    [[nodiscard]] double stdev_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.stdev_range(r0, r1) : 0.0;
    }

    void clear_cell(uint32_t col, size_t row) {
        auto sit = string_cols_.find(col);
        if (sit != string_cols_.end()) sit->second.erase(row);
        clear_numeric(col, row);
    }

    void set_value(uint32_t col, size_t row, const CellValue& v) {
        if (std::holds_alternative<double>(v)) set_number(col, row, std::get<double>(v));
        else if (std::holds_alternative<std::string>(v)) set_string(col, row, std::get<std::string>(v));
        else clear_cell(col, row);
    }

    // Visits every populated cell as fn(col, row, CellValue), in (col, row) order
    template <typename Fn>
    void for_each_cell(Fn&& fn) const {
        std::map<uint32_t, std::map<size_t, CellValue>> ordered;
        for (const auto& [c, column] : numeric_cols_) {
            for (size_t r = 0; r < column.values.size(); ++r) {
                if (column.has(r)) ordered[c].emplace(r, column.values[r]);
            }
        }
        for (const auto& [c, rows] : string_cols_) {
            for (const auto& [r, text] : rows) ordered[c].insert_or_assign(r, text);
        }
        for (const auto& [c, rows] : ordered) {
            for (const auto& [r, v] : rows) fn(c, r, v);
        }
    }

    // One past the last populated row / column (0, 0 for an empty sheet)
    [[nodiscard]] std::pair<uint32_t, size_t> used_extent() const {
        uint32_t cols = 0;
        size_t rows = 0;
        for (const auto& [c, column] : numeric_cols_) {
            for (size_t r = column.values.size(); r > 0; --r) {
                if (column.has(r - 1)) {
                    cols = std::max(cols, c + 1);
                    rows = std::max(rows, r);
                    break;
                }
            }
        }
        for (const auto& [c, entries] : string_cols_) {
            for (const auto& [r, text] : entries) {
                cols = std::max(cols, c + 1);
                rows = std::max(rows, r + 1);
            }
        }
        return {cols, rows};
    }

private:
    void clear_numeric(uint32_t col, size_t row) {
        auto nit = numeric_cols_.find(col);
        if (nit == numeric_cols_.end() || row >= nit->second.values.size()) return;
        nit->second.values[row] = 0.0;
        nit->second.presence_mask[row / 64].set(row % 64, false);
    }

    std::unordered_map<uint32_t, NumericColumn> numeric_cols_;
    std::unordered_map<uint32_t, std::unordered_map<size_t, std::string>> string_cols_;
};


struct SheetTab {
    std::string name{"Sheet1"};
    ColumnStore store;
};

class WorkbookStore {
public:
    WorkbookStore() {
        tabs_.push_back({"Sheet1", ColumnStore{}});
    }

    size_t add_sheet(std::string name = "") {
        if (name.empty()) {
            name = "Sheet" + std::to_string(tabs_.size() + 1);
        }
        tabs_.push_back({std::move(name), ColumnStore{}});
        active_idx_ = tabs_.size() - 1;
        return active_idx_;
    }

    bool select_sheet(size_t index) noexcept {
        if (index >= tabs_.size()) return false;
        active_idx_ = index;
        return true;
    }

    [[nodiscard]] size_t active_index() const noexcept { return active_idx_; }
    [[nodiscard]] size_t sheet_count() const noexcept { return tabs_.size(); }
    [[nodiscard]] SheetTab& active_sheet() noexcept { return tabs_[active_idx_]; }
    [[nodiscard]] const SheetTab& active_sheet() const noexcept { return tabs_[active_idx_]; }
    [[nodiscard]] const std::vector<SheetTab>& sheets() const noexcept { return tabs_; }
    [[nodiscard]] SheetTab& sheet_at(size_t index) { return tabs_.at(index); }

    // Case-insensitive lookup, as sheet names are used in formulas
    [[nodiscard]] std::optional<size_t> find_sheet(std::string_view name) const {
        const auto same = [](std::string_view a, std::string_view b) {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
                return std::tolower(x) == std::tolower(y);
            });
        };
        for (size_t i = 0; i < tabs_.size(); ++i) {
            if (same(tabs_[i].name, name)) return i;
        }
        return std::nullopt;
    }

private:
    std::vector<SheetTab> tabs_;
    size_t active_idx_{0};
};

} // namespace bos::sheets
