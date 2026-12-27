#pragma once
#include "DocumentBase.hpp"
#include "PieceTable.hpp"
#include <string>

namespace bos::word {

class WordDocument final : public bos::core::DocumentBase {
public:
    WordDocument();
    explicit WordDocument(std::string initial_text);

    PieceTable& buffer() noexcept { return buffer_; }
    [[nodiscard]] const PieceTable& buffer() const noexcept { return buffer_; }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override;
    bool deserialize_raw(std::span<const uint8_t> payload) override;

private:
    PieceTable buffer_;
};

} // namespace bos::word
