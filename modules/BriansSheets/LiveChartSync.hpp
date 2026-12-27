#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bos::sheets {

enum class LiveChartKind : uint8_t {
    Bar  = 0,
    Line = 1,
    Pie  = 2
};

struct LiveChartPoint {
    std::string label;
    double value{0.0};
    double share_ratio{0.0}; // Normalized [0.0, 1.0] for Pie slices
};

struct LiveChartSeries {
    size_t sheet_idx{0};
    std::string title{"Live Telemetry Chart"};
    LiveChartKind kind{LiveChartKind::Bar};
    uint32_t label_col{0};
    uint32_t value_col{1};
    size_t start_row{1};
    size_t end_row{4};
    std::vector<LiveChartPoint> points;
    double min_value{0.0};
    double max_value{1.0};
    double total_value{0.0};
    uint64_t sync_generation{0};
};

class LiveChartSyncEngine {
public:
    static void refresh_series(LiveChartSeries& chart, const ColumnStore& store) {
        chart.points.clear();
        chart.total_value = 0.0;
        chart.min_value = 0.0;
        chart.max_value = 1.0;

        bool first_num = true;
        for (size_t r = chart.start_row; r <= chart.end_row; ++r) {
            std::string lbl = format_label(store.get_cell(chart.label_col, r), r);
            double val = 0.0;
            const auto vcell = store.get_cell(chart.value_col, r);
            if (std::holds_alternative<double>(vcell)) {
                val = std::get<double>(vcell);
            }

            if (first_num) {
                chart.min_value = std::min(0.0, val);
                chart.max_value = std::max(1.0, val);
                first_num = false;
            } else {
                chart.min_value = std::min(chart.min_value, val);
                chart.max_value = std::max(chart.max_value, val);
            }

            if (val > 0.0) chart.total_value += val;
            chart.points.push_back(LiveChartPoint{std::move(lbl), val, 0.0});
        }

        if (chart.total_value > 0.0) {
            for (auto& pt : chart.points) {
                pt.share_ratio = std::max(0.0, pt.value) / chart.total_value;
            }
        }
        ++chart.sync_generation;
    }

private:
    [[nodiscard]] static std::string format_label(const CellValue& cell, size_t row_idx) {
        if (std::holds_alternative<std::string>(cell) && !std::get<std::string>(cell).empty()) {
            return std::get<std::string>(cell);
        }
        if (std::holds_alternative<double>(cell)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
            return std::string(buf);
        }
        return "Row " + std::to_string(row_idx + 1);
    }
};

} // namespace bos::sheets
