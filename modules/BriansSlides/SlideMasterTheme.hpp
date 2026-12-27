#pragma once
#include <cstdint>
#include <string_view>

namespace bos::slides {

enum class SlideThemeKind : uint8_t {
    DarkNebula     = 0,
    SolarizedLight = 1,
    Blueprint      = 2
};

struct SlideThemePalette {
    SlideThemeKind kind{SlideThemeKind::DarkNebula};
    std::string_view name{"Dark Nebula"};
    uint32_t canvas_bg_argb{0xFF0F172AU};
    uint32_t header_bg_argb{0xFF312E81U};
    uint32_t border_argb{0xFF6366F1U};
    uint32_t title_text_argb{0xFFF8FAFCU};
    uint32_t body_text_argb{0xFFCBD5E1U};
    uint32_t accent_argb{0xFF38BDF8U};
    bool draw_blueprint_grid{false};
};

class SlideMasterThemeEngine {
public:
    [[nodiscard]] static constexpr SlideThemePalette palette_for(SlideThemeKind kind) noexcept {
        switch (kind) {
            case SlideThemeKind::SolarizedLight:
                return SlideThemePalette{
                    SlideThemeKind::SolarizedLight,
                    "Solarized Light",
                    0xFFFDF6E3U, // Warm cream canvas
                    0xFFEEE8D5U, // Solarized base2 header
                    0xFF93A1A1U, // Base1 border
                    0xFF073642U, // Base02 dark ink title
                    0xFF586E75U, // Base01 body ink
                    0xFF2AA198U, // Solarized cyan accent
                    false
                };
            case SlideThemeKind::Blueprint:
                return SlideThemePalette{
                    SlideThemeKind::Blueprint,
                    "Blueprint",
                    0xFF0A2540U, // Engineering cobalt canvas
                    0xFF061A2EU, // Deep CAD header
                    0xFF38BDF8U, // Cyan drafting border
                    0xFFE0F2FEU, // Crisp white-cyan title
                    0xFFBAE6FDU, // Soft drafting ink
                    0xFF7DD3FCU, // Highlight cyan
                    true
                };
            case SlideThemeKind::DarkNebula:
            default:
                return SlideThemePalette{
                    SlideThemeKind::DarkNebula,
                    "Dark Nebula",
                    0xFF0F172AU,
                    0xFF312E81U,
                    0xFF6366F1U,
                    0xFFF8FAFCU,
                    0xFFCBD5E1U,
                    0xFF38BDF8U,
                    false
                };
        }
    }
};

} // namespace bos::slides
