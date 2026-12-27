#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace bos::sheets {

enum class ChartKind : uint8_t {
    Bar       = 0,
    Line      = 1,
    Sparkline = 2
};

struct SheetChartSpec {
    std::string title{"Series Chart"};
    ChartKind kind{ChartKind::Bar};
    uint32_t label_col{0};
    uint32_t value_col{1};
    size_t start_row{0};
    size_t end_row{5};
    float canvas_x{28.0f};
    float canvas_y{400.0f};
    float canvas_w{620.0f};
    float canvas_h{240.0f};
};

struct ChartPoint {
    std::string label;
    double value{0.0};
    float norm_y{0.0f}; // Normalized [0.0, 1.0]
};

class SheetChartEngine {
public:
    [[nodiscard]] static std::vector<ChartPoint> extract_series(
        const ColumnStore& store,
        const SheetChartSpec& spec) {
        std::vector<ChartPoint> pts;
        if (spec.end_row < spec.start_row) return pts;

        double min_v = 0.0;
        double max_v = 0.0;
        bool first_num = true;

        for (size_t r = spec.start_row; r <= spec.end_row; ++r) {
            auto val_cell = store.get_cell(spec.value_col, r);
            if (!std::holds_alternative<double>(val_cell)) continue;

            const double v = std::get<double>(val_cell);
            std::string lbl = "R" + std::to_string(r + 1);
            auto lbl_cell = store.get_cell(spec.label_col, r);
            if (std::holds_alternative<std::string>(lbl_cell)) {
                lbl = std::get<std::string>(lbl_cell);
            }

            if (first_num) {
                min_v = std::min(0.0, v);
                max_v = v;
                first_num = false;
            } else {
                min_v = std::min(min_v, v);
                max_v = std::max(max_v, v);
            }
            pts.push_back({std::move(lbl), v, 0.0f});
        }

        const double span = (max_v - min_v) > 1e-12 ? (max_v - min_v) : 1.0;
        for (auto& p : pts) {
            p.norm_y = static_cast<float>((p.value - min_v) / span);
        }
        return pts;
    }
};

} // namespace bos::sheets
