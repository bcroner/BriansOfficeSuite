#include "SlideDeck.hpp"
#include <cstring>

namespace bos::slides {

namespace {
void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
    const size_t pos = buf.size();
    buf.resize(pos + 4);
    std::memcpy(buf.data() + pos, &v, 4);
}

void write_str(std::vector<uint8_t>& buf, const std::string& s) {
    write_u32(buf, static_cast<uint32_t>(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
}

bool read_u32(std::span<const uint8_t> data, size_t& offset, uint32_t& out) {
    if (offset + 4 > data.size()) return false;
    std::memcpy(&out, data.data() + offset, 4);
    offset += 4;
    return true;
}

bool read_str(std::span<const uint8_t> data, size_t& offset, std::string& out) {
    uint32_t len = 0;
    if (!read_u32(data, offset, len) || offset + len > data.size()) return false;
    out.assign(reinterpret_cast<const char*>(data.data() + offset), len);
    offset += len;
    return true;
}
} // namespace

SlideDeckDocument::SlideDeckDocument() : DocumentBase(bos::core::DocumentType::Slides) {}

Slide& SlideDeckDocument::add_slide(std::string title) {
    slides_.push_back(Slide{std::move(title), TransitionType::Fade, 300, {}});
    return slides_.back();
}

std::vector<uint8_t> SlideDeckDocument::serialize_raw() const {
    std::vector<uint8_t> out(8, 0);
    std::memcpy(out.data(), "BOS_SLD1", 8);
    write_u32(out, static_cast<uint32_t>(slides_.size()));

    for (const auto& s : slides_) {
        write_str(out, s.title);
        out.push_back(static_cast<uint8_t>(s.transition));
        write_u32(out, s.transition_ms);
        write_u32(out, static_cast<uint32_t>(s.elements.size()));
        for (const auto& el : s.elements) {
            out.push_back(static_cast<uint8_t>(el.kind));
            write_u32(out, el.rgba_color);
            write_str(out, el.content);
        }
    }
    return out;
}

bool SlideDeckDocument::deserialize_raw(std::span<const uint8_t> payload) {
    if (payload.size() < 12 || std::memcmp(payload.data(), "BOS_SLD1", 8) != 0) return false;
    size_t offset = 8;
    uint32_t slide_count = 0;
    if (!read_u32(payload, offset, slide_count)) return false;

    std::vector<Slide> restored;
    restored.reserve(slide_count);

    for (uint32_t i = 0; i < slide_count; ++i) {
        Slide s;
        if (!read_str(payload, offset, s.title)) return false;
        if (offset + 1 > payload.size()) return false;
        s.transition = static_cast<TransitionType>(payload[offset++]);
        if (!read_u32(payload, offset, s.transition_ms)) return false;

        uint32_t el_count = 0;
        if (!read_u32(payload, offset, el_count)) return false;
        for (uint32_t j = 0; j < el_count; ++j) {
            if (offset + 1 > payload.size()) return false;
            SlideElement el;
            el.kind = static_cast<ElementKind>(payload[offset++]);
            if (!read_u32(payload, offset, el.rgba_color)) return false;
            if (!read_str(payload, offset, el.content)) return false;
            s.elements.push_back(std::move(el));
        }
        restored.push_back(std::move(s));
    }

    slides_ = std::move(restored);
    return true;
}

} // namespace bos::slides
