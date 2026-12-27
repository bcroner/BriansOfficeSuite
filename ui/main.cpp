#include <cassert>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <variant>
#include "DocumentBase.hpp"
#include "IGDCCodecBridge.hpp"
#include "ColumnStore.hpp"
#include "SQLCellBridge.hpp"

namespace {
class TestDoc final : public bos::core::DocumentBase {
public:
    TestDoc() : DocumentBase(bos::core::DocumentType::Word) {}
    std::string body{"BriansOfficeSuite IGDC lossless test payload"};

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override {
        return std::vector<uint8_t>(body.begin(), body.end());
    }
    bool deserialize_raw(std::span<const uint8_t> payload) override {
        body.assign(reinterpret_cast<const char*>(payload.data()), payload.size());
        return true;
    }
};
} // namespace

int main() {
    // 1. Verify .bos IGDC container round-trip
    TestDoc out_doc;
    const auto tmp_path = std::filesystem::temp_directory_path() / "bos_smoke_test.bos";
    assert(bos::core::IGDCCodecBridge::save_document(out_doc, tmp_path));

    TestDoc in_doc;
    in_doc.body.clear();
    assert(bos::core::IGDCCodecBridge::load_document(in_doc, tmp_path));
    assert(in_doc.body == out_doc.body);
    std::filesystem::remove(tmp_path);

    // 2. Verify BriansSheets =SQL(...) parser & dynamic array spiller
    auto parsed = bos::sheets::SQLCellBridge::parse_formula("=SQL(\"SELECT alloy, density FROM metals\", \"materials.bdb\")");
    assert(parsed.has_value());
    assert(parsed->query == "SELECT alloy, density FROM metals");
    assert(parsed->db_path == "materials.bdb");

    bos::sheets::ColumnStore store;
    bos::sheets::SQLResultTable table{
        {"alloy", "density"},
        {
            {std::string("Ti-6Al-4V"), 4.43},
            {std::string("Inconel-718"), 8.19}
        }
    };
    bos::sheets::SpillRegion region{};
    assert(bos::sheets::SQLCellBridge::evaluate_and_spill(store, 0, 0, table, region));
    assert(region.cols == 2 && region.rows == 3);
    assert(std::get<double>(store.get_cell(1, 2)) == 8.19);

    std::cout << "BriansOfficeSuite v0.1.0: All IGDC & BriansSheets SQL spill checks passed.\n";
    return 0;
}
