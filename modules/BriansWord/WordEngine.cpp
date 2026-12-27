#include "DocumentBase.hpp"
namespace bos::word {
class WordDocument final : public bos::core::DocumentBase {
public:
    WordDocument() : DocumentBase(bos::core::DocumentType::Word) {}
    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override { return {}; }
    bool deserialize_raw(std::span<const uint8_t> /*payload*/) override { return true; }
};
}
