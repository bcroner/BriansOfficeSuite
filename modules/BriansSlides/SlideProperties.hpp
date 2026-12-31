#pragma once
#include "SlideScene.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace bos::slides {

// Reads the look of a deck from the properties the app saves with it
[[nodiscard]] inline std::string property(const bos::core::PropertyMap& m, const std::string& key, const std::string& fallback = {}) {
    const auto it = m.find(key);
    return it == m.end() ? fallback : it->second;
}

[[nodiscard]] inline uint32_t color_property(const bos::core::PropertyMap& m, const std::string& key, uint32_t fallback) {
    const std::string v = property(m, key);
    return v.empty() ? fallback : static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 16));
}

[[nodiscard]] inline std::string color_text(uint32_t argb) {
    char b[16];
    std::snprintf(b, sizeof(b), "%08X", argb);
    return b;
}

[[nodiscard]] inline std::vector<SlideStyle> styles_from_properties(const SlideDeckDocument& deck) {
    const auto& d = deck.properties();
    SlideStyle base;
    const int theme = std::atoi(property(d, "theme", "0").c_str());
    base.palette = SlideMasterThemeEngine::palette_for(theme == 1 ? SlideThemeKind::SolarizedLight : theme == 2 ? SlideThemeKind::Blueprint : SlideThemeKind::DarkNebula);
    base.width = property(d, "aspect") == "4:3" ? 960.0f : 1280.0f;
    base.accent = color_property(d, "accent", base.palette.accent_argb);
    base.body = color_property(d, "body_color", base.palette.body_text_argb);
    base.title_scale = std::clamp(std::atoi(property(d, "title_scale", "2").c_str()), 1, 4);
    base.body_scale = std::clamp(std::atoi(property(d, "body_scale", "1").c_str()), 1, 3);
    base.title_align = std::clamp(std::atoi(property(d, "title_align", "0").c_str()), 0, 2);
    base.frame = property(d, "frame", "1") != "0";
    base.progress_bar = property(d, "progress_bar", "1") != "0";
    const std::string bullet = property(d, "bullet", "0");
    base.bullet = bullet == "1" ? "# " : bullet == "2" ? "\xC2\xBB " : "\xE2\x80\xA2 ";
    base.footer = property(d, "footer");
    base.date = property(d, "date");
    base.watermark = property(d, "watermark");

    std::vector<SlideStyle> out;
    const size_t n = deck.slides().size();
    for (size_t i = 0; i < n; ++i) {
        SlideStyle s = base;
        const auto& p = deck.slides()[i].props;
        s.background_top = color_property(p, "bg_top", base.palette.canvas_bg_argb);
        s.background_bottom = color_property(p, "bg_bottom", s.background_top);
        s.progress = static_cast<float>(i + 1) / static_cast<float>(n);
        if (property(d, "numbers", "1") != "0") s.number = std::to_string(i + 1) + " / " + std::to_string(n);
        out.push_back(std::move(s));
    }
    return out;
}

[[nodiscard]] inline std::unordered_map<size_t, std::string> notes_from_properties(const SlideDeckDocument& deck) {
    std::unordered_map<size_t, std::string> out;
    for (size_t i = 0; i < deck.slides().size(); ++i) {
        if (const std::string n = property(deck.slides()[i].props, "notes"); !n.empty()) out[i] = n;
    }
    return out;
}

} // namespace bos::slides
