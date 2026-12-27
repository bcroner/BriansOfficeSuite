#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bos::slides {

enum class TransitionEffect : uint8_t {
    None      = 0,
    Fade      = 1,
    SlideLeft = 2,
    Zoom      = 3
};

struct SlideTransitionSpec {
    TransitionEffect effect{TransitionEffect::Fade};
    uint32_t duration_ms{400};
};

class SlideTransitionAnimator {
public:
    void trigger(SlideTransitionSpec spec) noexcept {
        active_spec_ = spec;
        elapsed_ms_ = 0;
        in_progress_ = (spec.effect != TransitionEffect::None && spec.duration_ms > 0);
    }

    void advance_ms(uint32_t dt_ms) noexcept {
        if (!in_progress_) return;
        elapsed_ms_ += dt_ms;
        if (elapsed_ms_ >= active_spec_.duration_ms) {
            elapsed_ms_ = active_spec_.duration_ms;
            in_progress_ = false;
        }
    }

    [[nodiscard]] bool is_animating() const noexcept { return in_progress_; }
    [[nodiscard]] TransitionEffect effect() const noexcept { return active_spec_.effect; }

    // Normalized smoothstep progress [0.0, 1.0]
    [[nodiscard]] float progress() const noexcept {
        if (!in_progress_ || active_spec_.duration_ms == 0) return 1.0f;
        const float t = std::clamp(
            static_cast<float>(elapsed_ms_) / static_cast<float>(active_spec_.duration_ms),
            0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // Horizontal pixel offset for SlideLeft transition (starts at +viewport_w, eases to 0)
    [[nodiscard]] int32_t compute_offset_x(int32_t viewport_width) const noexcept {
        if (!in_progress_ || active_spec_.effect != TransitionEffect::SlideLeft) return 0;
        return static_cast<int32_t>(std::round((1.0f - progress()) * static_cast<float>(viewport_width)));
    }

    // Alpha multiplier [0.0, 1.0] for Fade transition
    [[nodiscard]] float compute_alpha() const noexcept {
        if (!in_progress_ || active_spec_.effect != TransitionEffect::Fade) return 1.0f;
        return progress();
    }

    // Scale multiplier [0.5, 1.0] for Zoom transition
    [[nodiscard]] float compute_zoom_scale() const noexcept {
        if (!in_progress_ || active_spec_.effect != TransitionEffect::Zoom) return 1.0f;
        return 0.5f + 0.5f * progress();
    }

private:
    SlideTransitionSpec active_spec_{};
    uint32_t elapsed_ms_{0};
    bool in_progress_{false};
};

} // namespace bos::slides
