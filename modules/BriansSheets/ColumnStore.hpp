#pragma once
#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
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

struct LinearRegressionResult {
    double slope{0.0};
    double intercept{0.0};
    double r_squared{0.0};
};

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

    [[nodiscard]] double average_range(size_t start_row, size_t end_row) const noexcept {
        if (values.empty() || start_row >= values.size()) return 0.0;
        const size_t clamped_end = std::min(end_row, values.size() - 1);
        const size_t count = clamped_end - start_row + 1;
        return sum_range(start_row, clamped_end) / static_cast<double>(count);
    }

    [[nodiscard]] double stdev_range(size_t start_row, size_t end_row) const noexcept {
        if (values.empty() || start_row >= values.size()) return 0.0;
        const size_t clamped_end = std::min(end_row, values.size() - 1);
        const size_t count = clamped_end - start_row + 1;
        if (count < 2) return 0.0;

        const double mean = average_range(start_row, clamped_end);
        const double* ptr = values.data() + start_row;
        size_t i = 0;
        double sq_diff_sum = 0.0;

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

    [[nodiscard]] double average_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.average_range(r0, r1) : 0.0;
    }

    [[nodiscard]] double stdev_column(uint32_t col, size_t r0, size_t r1) const {
        auto it = numeric_cols_.find(col);
        return (it != numeric_cols_.end()) ? it->second.stdev_range(r0, r1) : 0.0;
    }

    [[nodiscard]] double correl_columns(uint32_t col_x, uint32_t col_y, size_t r0, size_t r1) const {
        auto it_x = numeric_cols_.find(col_x);
        auto it_y = numeric_cols_.find(col_y);
        if (it_x == numeric_cols_.end() || it_y == numeric_cols_.end()) return 0.0;

        const size_t max_r = std::min({r1, it_x->second.values.size() - 1, it_y->second.values.size() - 1});
        if (r0 > max_r) return 0.0;
        const size_t count = max_r - r0 + 1;

        const double mean_x = it_x->second.average_range(r0, max_r);
        const double mean_y = it_y->second.average_range(r0, max_r);
        const double* px = it_x->second.values.data() + r0;
        const double* py = it_y->second.values.data() + r0;

        size_t i = 0;
        double sum_xy = 0.0, sum_xx = 0.0, sum_yy = 0.0;

#if defined(BOS_SIMD_NEON)
        const float64x2_t vmx = vdupq_n_f64(mean_x);
        const float64x2_t vmy = vdupq_n_f64(mean_y);
        float64x2_t vxy = vdupq_n_f64(0.0);
        float64x2_t vxx = vdupq_n_f64(0.0);
        float64x2_t vyy = vdupq_n_f64(0.0);
        for (; i + 2 <= count; i += 2) {
            float64x2_t dx = vsubq_f64(vld1q_f64(px + i), vmx);
            float64x2_t dy = vsubq_f64(vld1q_f64(py + i), vmy);
            vxy = vfmaq_f64(vxy, dx, dy);
            vxx = vfmaq_f64(vxx, dx, dx);
            vyy = vfmaq_f64(vyy, dy, dy);
        }
        sum_xy = vaddvq_f64(vxy);
        sum_xx = vaddvq_f64(vxx);
        sum_yy = vaddvq_f64(vyy);
#elif defined(BOS_SIMD_AVX2)
        const __m256d vmx = _mm256_set1_pd(mean_x);
        const __m256d vmy = _mm256_set1_pd(mean_y);
        __m256d vxy = _mm256_setzero_pd();
        __m256d vxx = _mm256_setzero_pd();
        __m256d vyy = _mm256_setzero_pd();
        for (; i + 4 <= count; i += 4) {
            __m256d dx = _mm256_sub_pd(_mm256_loadu_pd(px + i), vmx);
            __m256d dy = _mm256_sub_pd(_mm256_loadu_pd(py + i), vmy);
            vxy = _mm256_fmadd_pd(dx, dy, vxy);
            vxx = _mm256_fmadd_pd(dx, dx, vxx);
            vyy = _mm256_fmadd_pd(dy, dy, vyy);
        }
        alignas(32) double lxy[4], lxx[4], lyy[4];
        _mm256_store_pd(lxy, vxy);
        _mm256_store_pd(lxx, vxx);
        _mm256_store_pd(lyy, vyy);
        sum_xy = lxy[0] + lxy[1] + lxy[2] + lxy[3];
        sum_xx = lxx[0] + lxx[1] + lxx[2] + lxx[3];
        sum_yy = lyy[0] + lyy[1] + lyy[2] + lyy[3];
#endif

        for (; i < count; ++i) {
            const double dx = px[i] - mean_x;
            const double dy = py[i] - mean_y;
            sum_xy += dx * dy;
            sum_xx += dx * dx;
            sum_yy += dy * dy;
        }

        const double denom = std::sqrt(sum_xx * sum_yy);
        return (denom > 0.0) ? (sum_xy / denom) : 0.0;
    }

    [[nodiscard]] LinearRegressionResult linest_columns(uint32_t col_y, uint32_t col_x, size_t r0, size_t r1) const {
        LinearRegressionResult res{};
        auto it_x = numeric_cols_.find(col_x);
        auto it_y = numeric_cols_.find(col_y);
        if (it_x == numeric_cols_.end() || it_y == numeric_cols_.end()) return res;

        const size_t max_r = std::min({r1, it_x->second.values.size() - 1, it_y->second.values.size() - 1});
        if (r0 > max_r) return res;

        const double mean_x = it_x->second.average_range(r0, max_r);
        const double mean_y = it_y->second.average_range(r0, max_r);
        const double sd_x = it_x->second.stdev_range(r0, max_r);
        const double sd_y = it_y->second.stdev_range(r0, max_r);
        const double r = correl_columns(col_x, col_y, r0, max_r);

        if (sd_x > 0.0) {
            res.slope = r * (sd_y / sd_x);
            res.intercept = mean_y - res.slope * mean_x;
            res.r_squared = r * r;
        }
        return res;
    }

    void clear_cell(uint32_t col, size_t row) {
        auto sit = string_cols_.find(col);
        if (sit != string_cols_.end()) sit->second.erase(row);
        auto nit = numeric_cols_.find(col);
        if (nit != numeric_cols_.end() && row < nit->second.values.size()) {
            nit->second.values.at(row) = 0.0;
            nit->second.presence_mask.at(row / 64).set(row % 64, false);
        }
    }

private:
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

private:
    std::vector<SheetTab> tabs_;
    size_t active_idx_{0};
};

} // namespace bos::sheets
