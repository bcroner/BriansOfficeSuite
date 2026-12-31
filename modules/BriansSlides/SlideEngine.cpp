#include "SlideDeck.hpp"

namespace bos::slides {

SlideDeckDocument::SlideDeckDocument() : DocumentBase(bos::core::DocumentType::Slides) {}

Slide& SlideDeckDocument::add_slide(std::string title) {
    Slide s;
    s.title = std::move(title);
    slides_.push_back(std::move(s));
    return slides_.back();
}

std::vector<uint8_t> SlideDeckDocument::serialize_raw() const {
    bos::core::ByteWriter w;
    w.bytes("BOS_SLD2");
    w.u32(static_cast<uint32_t>(slides_.size()));
    for (const auto& s : slides_) {
        w.str(s.title);
        w.u8(static_cast<uint8_t>(s.transition));
        w.u32(s.transition_ms);
        w.u32(static_cast<uint32_t>(s.elements.size()));
        for (const auto& el : s.elements) {
            w.u8(static_cast<uint8_t>(el.kind));
            w.u32(el.rgba_color);
            w.str(el.content);
            for (float v : {el.position.x, el.position.y, el.size.x, el.size.y}) w.f32(v);
            w.u32(static_cast<uint32_t>(el.control_points.size()));
            for (const auto& p : el.control_points) { w.f32(p.x); w.f32(p.y); }
        }
        w.props(s.props);
    }
    w.props(props_);
    return w.take();
}

bool SlideDeckDocument::deserialize_raw(std::span<const uint8_t> payload) {
    bos::core::ByteReader in(payload);
    const bool v1 = in.magic("BOS_SLD1"); // Had no positions, sizes, notes or styles
    if (!v1 && !in.magic("BOS_SLD2")) return false;

    uint32_t slide_count = 0;
    if (!in.u32(slide_count)) return false;
    std::vector<Slide> restored;
    for (uint32_t i = 0; i < slide_count; ++i) {
        Slide s;
        uint8_t transition = 0;
        uint32_t elements = 0;
        if (!in.str(s.title) || !in.u8(transition) || !in.u32(s.transition_ms) || !in.u32(elements)) return false;
        s.transition = static_cast<TransitionType>(transition);
        for (uint32_t j = 0; j < elements; ++j) {
            SlideElement el;
            uint8_t kind = 0;
            uint32_t points = 0;
            if (!in.u8(kind) || !in.u32(el.rgba_color) || !in.str(el.content)) return false;
            el.kind = static_cast<ElementKind>(kind);
            if (v1) {
                el.position = {60.0f, 180.0f + 120.0f * static_cast<float>(j)};
            } else {
                if (!in.f32(el.position.x) || !in.f32(el.position.y) || !in.f32(el.size.x) || !in.f32(el.size.y) || !in.u32(points) || points > in.remaining() / 8) return false;
                el.control_points.resize(points);
                for (auto& p : el.control_points) if (!in.f32(p.x) || !in.f32(p.y)) return false;
            }
            s.elements.push_back(std::move(el));
        }
        if (!v1 && !in.props(s.props)) return false;
        restored.push_back(std::move(s));
    }
    bos::core::PropertyMap props;
    if (!v1 && !in.props(props)) return false;

    slides_ = std::move(restored);
    props_ = std::move(props);
    return true;
}

} // namespace bos::slides
