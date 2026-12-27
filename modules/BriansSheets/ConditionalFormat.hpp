#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace bos::sheets {

enum class CondRuleKind : uint8_t {
    GreaterThan = 0,
    LessThan    = 1,
    EqualTo     = 2,
    ColorScale  = 3
};

struct ConditionalFormatRule {
    CondRuleKind kind{CondRuleKind::GreaterThan};
    uint32_t min_col{0};
    size_t min_row{0};
    uint32_t max_col{0};
    size_t max_row{0};
    double threshold{0.0};
    uint32_t highlight_argb{0xFF14532DU}; // Primary / high-scale ARGB color
    uint32_t low_scale_argb{0xFF7F1D1DU}; // Low-scale ARGB color for ColorScale
};

class ConditionalFormatEngine {
public:
    [[nodiscard]] static std::optional<uint32_t> evaluate_cell_bg(
        const ColumnStore& store,
        const std::vector<ConditionalFormatRule>& rules,
        uint32_t col,
        size_t row) noexcept {
        const auto cell = store.get_cell(col, row);
        if (!std::holds_alternative<double>(cell)) return std::nullopt;
        const double val = std::get<double>(cell);

        std::optional<uint32_t> matched_argb;
        for (const auto& rule : rules) {
            const uint32_t c0 = std::min(rule.min_col, rule.max_col);
            const uint32_t c1 = std::max(rule.min_col, rule.max_col);
            const size_t r0 = std::min(rule.min_row, rule.max_row);
            const size_t r1 = std::max(rule.min_row, rule.max_row);
            if (col < c0 || col > c1 || row < r0 || row > r1) continue;

            if (rule.kind == CondRuleKind::GreaterThan && val > rule.threshold) {
                matched_argb = rule.highlight_argb;
            } else if (rule.kind == CondRuleKind::LessThan && val < rule.threshold) {
                matched_argb = rule.highlight_argb;
            } else if (rule.kind == CondRuleKind::EqualTo && std::abs(val - rule.threshold) < 1e-9) {
                matched_argb = rule.highlight_argb;
            } else if (rule.kind == CondRuleKind::ColorScale) {
                double lo = val;
                double hi = val;
                for (size_t r = r0; r <= r1; ++r) {
                    for (uint32_t c = c0; c <= c1; ++c) {
                        const auto v = store.get_cell(c, r);
                        if (std::holds_alternative<double>(v)) {
                            const double d = std::get<double>(v);
                            lo = std::min(lo, d);
                            hi = std::max(hi, d);
                        }
                    }
                }
                const double span = (hi - lo) > 1e-12 ? (hi - lo) : 1.0;
                const float t = static_cast<float>(std::clamp((val - lo) / span, 0.0, 1.0));
                matched_argb = lerp_argb(rule.low_scale_argb, rule.highlight_argb, t);
            }
        }
        return matched_argb;
    }

private:
    [[nodiscard]] static uint32_t lerp_argb(uint32_t c0, uint32_t c1, float t) noexcept {
        const auto ch = [&](int shift) -> uint32_t {
            const float a = static_cast<float>((c0 >> shift) & 0xFFU);
            const float b = static_cast<float>((c1 >> shift) & 0xFFU);
            return static_cast<uint32_t>(std::round(a + (b - a) * t)) & 0xFFU;
        };
        return (ch(24) << 24) | (ch(16) << 16) | (ch(8) << 8) | ch(0);
    }
};

} // namespace bos::sheets
