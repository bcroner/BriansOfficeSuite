#pragma once
#include "FontMetrics.hpp"
#include "MermaidLayout.hpp"
#include "SlideDeck.hpp"
#include "SlideMasterTheme.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace bos::slides {

// Everything that decides how a slide looks besides its own content
struct SlideStyle {
    SlideThemePalette palette{};
    float width{1280.0f}; // 1280x720 for 16:9, 960x720 for 4:3
    float height{720.0f};
    uint32_t background_top{0xFF0F172AU};
    uint32_t background_bottom{0xFF0F172AU};
    uint32_t accent{0xFF38BDF8U};
    uint32_t body{0xFFCBD5E1U};
    int title_scale{2};
    int body_scale{1};
    int title_align{0}; // 0 left, 1 centre, 2 right
    bool frame{true};
    bool progress_bar{true};
    float progress{1.0f};
    std::string bullet{"\xE2\x80\xA2 "};
    std::string footer;
    std::string date;
    std::string number;
    std::string watermark;
};

struct SceneShape {
    enum class Kind : uint8_t { FillRect, StrokeRect, Line, Polygon, Text };
    Kind kind{Kind::FillRect};
    float x{0}, y{0}, w{0}, h{0}; // Line: from (x, y) to (w, h). Text: (x, y) is the top left corner
    uint32_t argb{0xFFFFFFFFU};
    float size{0}; // Line width or font size
    bool bold{false};
    std::string text;
    std::vector<Vec2> points;
};

struct ChartData {
    std::string kind; // BAR, LINE or PIE
    std::string title;
    std::vector<std::pair<std::string, double>> points;
};

// Turns a slide into plain shapes. The window, the PDF writer and the HTML export all
// draw these, so a slide looks the same everywhere.
class SlideScene {
public:
    // Chart elements are stored as "CHART|BAR|Title|label:value,label:value"
    [[nodiscard]] static std::optional<ChartData> parse_chart(const std::string& s) {
        if (!s.starts_with("CHART|")) return std::nullopt;
        const size_t a = s.find('|', 6), b = a == std::string::npos ? a : s.find('|', a + 1);
        if (b == std::string::npos) return std::nullopt;
        ChartData c{s.substr(6, a - 6), s.substr(a + 1, b - a - 1), {}};
        for (size_t pos = b + 1; pos < s.size();) {
            const size_t end = std::min(s.find(',', pos), s.size());
            const std::string item = s.substr(pos, end - pos);
            if (const size_t colon = item.rfind(':'); colon != std::string::npos) c.points.emplace_back(item.substr(0, colon), std::strtod(item.c_str() + colon + 1, nullptr));
            pos = end + 1;
        }
        return c;
    }

    [[nodiscard]] static std::vector<SceneShape> build(const Slide& slide, const SlideStyle& st, const bos::core::FontMetrics::Measure& measure) {
        SlideScene s(st, measure);
        s.background();
        s.title(slide.title);
        for (const auto& el : slide.elements) s.element(el);
        s.decorations();
        return std::move(s.out_);
    }

private:
    SlideScene(const SlideStyle& st, const bos::core::FontMetrics::Measure& m) : st_(st), measure_(m) {}

    void rect(float x, float y, float w, float h, uint32_t c) { out_.push_back({SceneShape::Kind::FillRect, x, y, w, h, c, 0, false, {}, {}}); }
    void stroke(float x, float y, float w, float h, uint32_t c, float width = 2) { out_.push_back({SceneShape::Kind::StrokeRect, x, y, w, h, c, width, false, {}, {}}); }
    void line(Vec2 a, Vec2 b, uint32_t c, float width = 2) { out_.push_back({SceneShape::Kind::Line, a.x, a.y, b.x, b.y, c, width, false, {}, {}}); }
    void polygon(std::vector<Vec2> p, uint32_t c) { out_.push_back({SceneShape::Kind::Polygon, 0, 0, 0, 0, c, 0, false, {}, std::move(p)}); }
    void text(float x, float y, std::string t, float size, uint32_t c, bool bold = false) {
        if (!t.empty()) out_.push_back({SceneShape::Kind::Text, x, y, 0, 0, c, size, bold, std::move(t), {}});
    }
    void centred(float x, float w, float y, const std::string& t, float size, uint32_t c, bool bold = false) { text(x + (w - measure_(t, size, bold)) / 2, y, t, size, c, bold); }

    static uint32_t mix(uint32_t a, uint32_t b, float t) {
        uint32_t out = 0xFF000000U;
        for (int shift : {16, 8, 0}) {
            const auto x = static_cast<float>((a >> shift) & 0xFFU), y = static_cast<float>((b >> shift) & 0xFFU);
            out |= static_cast<uint32_t>(x + (y - x) * t + 0.5f) << shift;
        }
        return out;
    }

    void background() {
        if (st_.background_top == st_.background_bottom) rect(0, 0, st_.width, st_.height, st_.background_top);
        else {
            constexpr int kBands = 48;
            const float h = st_.height / kBands;
            for (int i = 0; i < kBands; ++i) rect(0, h * static_cast<float>(i), st_.width, h + (i + 1 < kBands ? 1.0f : 0.0f), mix(st_.background_top, st_.background_bottom, static_cast<float>(i) / (kBands - 1)));
        }
        if (st_.palette.draw_blueprint_grid) {
            for (float x = 40; x < st_.width; x += 40) line({x, 0}, {x, st_.height}, 0xFF1E3A8AU, 1);
            for (float y = 40; y < st_.height; y += 40) line({0, y}, {st_.width, y}, 0xFF1E3A8AU, 1);
        }
        rect(0, 0, st_.width, kHeader, st_.palette.header_bg_argb);
        rect(0, kHeader, st_.width, 3, st_.accent);
        if (!st_.watermark.empty()) centred(0, st_.width, st_.height * 0.45f, st_.watermark, 84, mix(st_.background_top, st_.palette.border_argb, 0.28f), true);
    }

    void title(const std::string& t) {
        float size = 20.0f + 10.0f * static_cast<float>(st_.title_scale);
        const float room = st_.width - 96;
        while (size > 16 && measure_(t, size, true) > room) size -= 1; // Shrink to fit on one line
        const float w = measure_(t, size, true);
        const float x = st_.title_align == 1 ? (st_.width - w) / 2 : st_.title_align == 2 ? st_.width - 48 - w : 48;
        text(x, (kHeader - size) / 2 - 2, t, size, st_.palette.title_text_argb, true);
    }

    void element(const SlideElement& el) {
        if (const auto chart = parse_chart(el.content)) { draw_chart(*chart, el); return; }
        switch (el.kind) {
            case ElementKind::MermaidDiagram: diagram(el); break;
            case ElementKind::VectorRect:
                rect(el.position.x, el.position.y, el.size.x, el.size.y, el.rgba_color == 0xFFFFFFFFU ? st_.palette.header_bg_argb : el.rgba_color | 0xFF000000U);
                stroke(el.position.x, el.position.y, el.size.x, el.size.y, st_.accent);
                body(el);
                break;
            case ElementKind::VectorPath:
                for (size_t i = 1; i < el.control_points.size(); ++i) {
                    const auto at = [&](size_t k) { return Vec2{el.position.x + el.control_points[k].x, el.position.y + el.control_points[k].y}; };
                    line(at(i - 1), at(i), st_.accent, 3);
                }
                break;
            case ElementKind::TextBox: case ElementKind::Mesh3D: body(el); break;
        }
    }

    void body(const SlideElement& el) {
        const float size = 14.0f + 8.0f * static_cast<float>(st_.body_scale);
        float y = el.position.y + 8;
        size_t pos = 0;
        while (pos <= el.content.size()) {
            const size_t nl = std::min(el.content.find('\n', pos), el.content.size());
            std::string row = el.content.substr(pos, nl - pos);
            pos = nl + 1;
            float indent = 0;
            if (row.starts_with("- ") || row.starts_with("* ")) {
                text(el.position.x + 12, y, st_.bullet, size, st_.accent, true);
                indent = measure_(st_.bullet, size, true) + 6;
                row.erase(0, 2);
            }
            for (const auto& l : bos::core::FontMetrics::wrap(row, size, false, std::max(40.0f, el.size.x - 24 - indent), measure_)) {
                text(el.position.x + 12 + indent, y, l, size, st_.body);
                y += size * 1.35f;
            }
        }
    }

    void diagram(const SlideElement& el) {
        auto scene = MermaidLayoutEngine::layout_flowchart(el.content, {0, 0});
        if (scene.nodes.empty()) { body(el); return; } // Not a flowchart: show the text
        float w = 1, h = 1;
        for (auto& n : scene.nodes) { w = std::max(w, n.position.x + n.size.x); h = std::max(h, n.position.y + n.size.y); }
        const float k = std::min({el.size.x / w, el.size.y / h, 1.6f}); // Fit the element's box
        const float ox = el.position.x + (el.size.x - w * k) / 2, oy = el.position.y;
        const auto at = [&](Vec2 p) { return Vec2{ox + p.x * k, oy + p.y * k}; };
        for (const auto& e : scene.edges) {
            const Vec2 a = at(e.start_pt), b = at(e.end_pt);
            line(a, b, st_.accent, 2);
            const float len = std::hypot(b.x - a.x, b.y - a.y);
            if (len > 1) {
                const float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len, z = 11 * std::min(1.0f, k);
                polygon({b, {b.x - z * ux + z * 0.45f * uy, b.y - z * uy - z * 0.45f * ux}, {b.x - z * ux - z * 0.45f * uy, b.y - z * uy + z * 0.45f * ux}}, st_.accent);
            }
            if (!e.label.empty()) text((a.x + b.x) / 2 + 6, (a.y + b.y) / 2 - 8 * k, e.label, 14 * k, st_.body);
        }
        for (const auto& n : scene.nodes) {
            const Vec2 p = at(n.position);
            rect(p.x, p.y, n.size.x * k, n.size.y * k, st_.palette.header_bg_argb);
            stroke(p.x, p.y, n.size.x * k, n.size.y * k, st_.accent);
            float size = 18 * k;
            while (size > 6 && measure_(n.label, size, false) > n.size.x * k - 8) size -= 0.5f;
            centred(p.x, n.size.x * k, p.y + (n.size.y * k - size) / 2 - 1, n.label, size, st_.palette.title_text_argb);
        }
    }

    void draw_chart(const ChartData& c, const SlideElement& el) {
        const float x = el.position.x, y = el.position.y, w = el.size.x, h = el.size.y;
        rect(x, y, w, h, st_.palette.header_bg_argb);
        stroke(x, y, w, h, st_.palette.border_argb, 1);
        text(x + 16, y + 10, c.title, 20, st_.palette.title_text_argb, true);
        if (c.points.empty()) return;
        static constexpr uint32_t kColors[] = {0xFF38BDF8U, 0xFF34D399U, 0xFFF59E0BU, 0xFFA78BFAU, 0xFFF87171U, 0xFF22D3EEU, 0xFFFB7185U, 0xFFA3E635U};
        const auto number = [](double v) { char b[32]; std::snprintf(b, sizeof(b), "%.4g", v); return std::string(b); };
        const auto n = static_cast<float>(c.points.size());

        if (c.kind == "PIE") {
            double total = 0;
            for (const auto& p : c.points) total += std::max(0.0, p.second);
            if (total <= 0) return;
            const float r = std::min(w * 0.28f, (h - 60) / 2), cx = x + 30 + r, cy = y + 44 + r;
            double angle = -1.5707963;
            float ly = y + 48;
            for (size_t i = 0; i < c.points.size(); ++i) {
                const double share = std::max(0.0, c.points[i].second) / total, sweep = share * 6.2831853;
                const int steps = std::max(1, static_cast<int>(std::ceil(sweep / 0.08)));
                for (int k = 0; k < steps; ++k) { // Thin triangles: every renderer can fill those
                    const double a = angle + sweep * k / steps, b = angle + sweep * (k + 1) / steps + 0.004;
                    polygon({{cx, cy}, {cx + r * static_cast<float>(std::cos(a)), cy + r * static_cast<float>(std::sin(a))}, {cx + r * static_cast<float>(std::cos(b)), cy + r * static_cast<float>(std::sin(b))}}, kColors[i % 8]);
                }
                angle += sweep;
                rect(cx + r + 30, ly + 2, 14, 14, kColors[i % 8]);
                char pct[32];
                std::snprintf(pct, sizeof(pct), " (%.1f%%)", share * 100);
                text(cx + r + 52, ly, c.points[i].first + pct, 16, st_.body);
                ly += 24;
            }
            return;
        }

        double hi = 0, lo = 0;
        for (const auto& p : c.points) { hi = std::max(hi, p.second); lo = std::min(lo, p.second); }
        if (hi == lo) hi = lo + 1;
        const float left = x + 40, top = y + 60, pw = w - 70, ph = h - 100;
        const auto py = [&](double v) { return top + ph * static_cast<float>((hi - v) / (hi - lo)); };
        line({left, top}, {left, top + ph}, st_.body, 1);
        line({left, py(0)}, {left + pw, py(0)}, st_.body, 1);
        const float slot = pw / n;
        Vec2 prev{};
        for (size_t i = 0; i < c.points.size(); ++i) {
            const float sx = left + slot * static_cast<float>(i);
            const float vy = py(c.points[i].second);
            if (c.kind == "LINE") {
                const Vec2 p{sx + slot / 2, vy};
                if (i > 0) line(prev, p, st_.accent, 3);
                rect(p.x - 4, p.y - 4, 8, 8, st_.accent);
                prev = p;
            } else {
                rect(sx + slot * 0.15f, std::min(vy, py(0)), slot * 0.7f, std::abs(py(0) - vy), st_.accent);
            }
            centred(sx, slot, (c.points[i].second < 0 ? py(0) : vy) - 20, number(c.points[i].second), 14, st_.palette.title_text_argb);
            std::string label = c.points[i].first;
            while (label.size() > 1 && measure_(label, 14, false) > slot - 4) label.pop_back();
            centred(sx, slot, top + ph + 8, label, 14, st_.body);
        }
    }

    void decorations() {
        const float y = st_.height - 34;
        text(24, y, st_.date, 16, st_.body);
        centred(0, st_.width, y, st_.footer, 16, st_.body);
        text(st_.width - 24 - measure_(st_.number, 16, false), y, st_.number, 16, st_.body);
        if (st_.progress_bar) rect(0, st_.height - 6, st_.width * std::clamp(st_.progress, 0.0f, 1.0f), 6, st_.accent);
        if (st_.frame) stroke(1, 1, st_.width - 2, st_.height - 2, st_.accent, 2);
    }

    static constexpr float kHeader = 88.0f;
    const SlideStyle& st_;
    const bos::core::FontMetrics::Measure& measure_;
    std::vector<SceneShape> out_;
};

} // namespace bos::slides
