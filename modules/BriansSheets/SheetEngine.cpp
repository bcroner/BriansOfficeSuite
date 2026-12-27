#include "ColumnStore.hpp"
#include "SQLCellBridge.hpp"
#include "DocumentBase.hpp"
#include <cstring>

namespace bos::sheets {

class WorkbookDocument final : public bos::core::DocumentBase {
public:
    WorkbookDocument() : DocumentBase(bos::core::DocumentType::Sheets) {}

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override {
        // Canonical binary header for sheet serialization
        std::vector<uint8_t> buf(8, 0);
        std::memcpy(buf.data(), "BOS_SHT1", 8);
        return buf;
    }

    bool deserialize_raw(std::span<const uint8_t> payload) override {
        return payload.size() >= 8 && std::memcmp(payload.data(), "BOS_SHT1", 8) == 0;
    }

    ColumnStore& active_sheet() noexcept { return sheet_; }

private:
    ColumnStore sheet_;
};

} // namespace bos::sheets
