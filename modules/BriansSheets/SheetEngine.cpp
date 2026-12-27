#include "ColumnStore.hpp"
#include "DocumentBase.hpp"

namespace bos::sheets {

class WorkbookDocument final : public bos::core::DocumentBase {
public:
    WorkbookDocument() : DocumentBase(bos::core::DocumentType::Sheets) {}
    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override { return {}; }
    bool deserialize_raw(std::span<const uint8_t> /*payload*/) override { return true; }

    ColumnStore& active_sheet() noexcept { return sheet_; }
private:
    ColumnStore sheet_;
};

} // namespace bos::sheets
