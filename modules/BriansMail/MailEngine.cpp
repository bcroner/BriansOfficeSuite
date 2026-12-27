#include "DocumentBase.hpp"
namespace bos::mail {
class MailStoreDocument final : public bos::core::DocumentBase {
public:
    MailStoreDocument() : DocumentBase(bos::core::DocumentType::Mail) {}
    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override { return {}; }
    bool deserialize_raw(std::span<const uint8_t> /*payload*/) override { return true; }
};
}
