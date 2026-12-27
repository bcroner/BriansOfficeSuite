#include "WordEngine.hpp"
#include <cstring>

namespace bos::word {

WordDocument::WordDocument() : DocumentBase(bos::core::DocumentType::Word) {}

WordDocument::WordDocument(std::string initial_text)
    : DocumentBase(bos::core::DocumentType::Word), buffer_(std::move(initial_text)) {}

std::vector<uint8_t> WordDocument::serialize_raw() const {
    const std::string text = buffer_.str();
    const uint64_t len = text.size();
    std::vector<uint8_t> out(8 + sizeof(uint64_t) + text.size(), 0);
    std::memcpy(out.data(), "BOS_WRD1", 8);
    std::memcpy(out.data() + 8, &len, sizeof(uint64_t));
    if (!text.empty()) {
        std::memcpy(out.data() + 16, text.data(), text.size());
    }
    return out;
}

bool WordDocument::deserialize_raw(std::span<const uint8_t> payload) {
    if (payload.size() < 16 || std::memcmp(payload.data(), "BOS_WRD1", 8) != 0) return false;
    uint64_t len = 0;
    std::memcpy(&len, payload.data() + 8, sizeof(uint64_t));
    if (payload.size() < 16 + len) return false;
    std::string restored(reinterpret_cast<const char*>(payload.data() + 16), static_cast<size_t>(len));
    buffer_ = PieceTable(std::move(restored));
    return true;
}

} // namespace bos::word
