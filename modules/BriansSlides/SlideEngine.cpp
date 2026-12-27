#include "DocumentBase.hpp"
namespace bos::slides {
class SlideDeckDocument final : public bos::core::DocumentBase {
public:
    SlideDeckDocument() : DocumentBase(bos::core::DocumentType::Slides) {}
    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override { return {}; }
    bool deserialize_raw(std::span<const uint8_t> /*payload*/) override { return true; }
};
}
