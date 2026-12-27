#pragma once
#include "DocumentBase.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace bos::slides {

enum class ElementKind : uint8_t {
    TextBox        = 0x01,
    VectorRect     = 0x02,
    VectorPath     = 0x03,
    MermaidDiagram = 0x04,
    Mesh3D         = 0x05
};

enum class TransitionType : uint8_t {
    None     = 0x00,
    Fade     = 0x01,
    Slide    = 0x02,
    Cube3D   = 0x03
};

struct Vec2 {
    float x{0.0f};
    float y{0.0f};
};

struct SlideElement {
    ElementKind kind{ElementKind::TextBox};
    Vec2 position{0.0f, 0.0f};
    Vec2 size{200.0f, 100.0f};
    uint32_t rgba_color{0xFFFFFFFF};
    std::string content; // Text, SVG path commands, or Mermaid source
    std::vector<Vec2> control_points;
};

struct Slide {
    std::string title;
    TransitionType transition{TransitionType::Fade};
    uint32_t transition_ms{300};
    std::vector<SlideElement> elements;

    void add_textbox(Vec2 pos, Vec2 sz, std::string text) {
        elements.push_back(SlideElement{ElementKind::TextBox, pos, sz, 0xFFFFFFFF, std::move(text), {}});
    }

    void add_mermaid(Vec2 pos, Vec2 sz, std::string mermaid_code) {
        elements.push_back(SlideElement{ElementKind::MermaidDiagram, pos, sz, 0x00E5FFFF, std::move(mermaid_code), {}});
    }
};

class SlideDeckDocument final : public bos::core::DocumentBase {
public:
    SlideDeckDocument();

    Slide& add_slide(std::string title);
    void add_element(size_t slide_idx, SlideElement el) { if (slide_idx < slides_.size()) slides_[slide_idx].elements.push_back(std::move(el)); }
    [[nodiscard]] const std::vector<Slide>& slides() const noexcept { return slides_; }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override;
    bool deserialize_raw(std::span<const uint8_t> payload) override;

private:
    std::vector<Slide> slides_;
};

} // namespace bos::slides
