#pragma once
#include "ColumnStore.hpp"
#include "CellNumberFormat.hpp"
#include "../../core/ByteStream.hpp"
#include "../../core/DocumentBase.hpp"
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace bos::sheets {

// A complete workbook: every tab, the formulas ("sheet:col:row" -> "=..."), number
// formats and view settings.
class WorkbookDocument final : public bos::core::DocumentBase {
public:
    explicit WorkbookDocument(std::string title = "Untitled Workbook")
        : bos::core::DocumentBase(bos::core::DocumentType::Sheets) {
        metadata().title = std::move(title);
    }

    WorkbookStore& workbook() noexcept { return workbook_; }
    [[nodiscard]] const WorkbookStore& workbook() const noexcept { return workbook_; }
    std::unordered_map<std::string, std::string>& formulas() noexcept { return formulas_; }
    [[nodiscard]] const std::unordered_map<std::string, std::string>& formulas() const noexcept { return formulas_; }
    std::unordered_map<std::string, CellNumberFormat>& number_formats() noexcept { return formats_; }
    [[nodiscard]] const std::unordered_map<std::string, CellNumberFormat>& number_formats() const noexcept { return formats_; }
    bos::core::PropertyMap& properties() noexcept { return props_; }
    [[nodiscard]] const bos::core::PropertyMap& properties() const noexcept { return props_; }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override {
        bos::core::ByteWriter w;
        w.bytes("BOS_WB01");
        w.u32(static_cast<uint32_t>(workbook_.sheet_count()));
        w.u32(static_cast<uint32_t>(workbook_.active_index()));
        for (const auto& tab : workbook_.sheets()) {
            w.str(tab.name);
            uint32_t count = 0;
            tab.store.for_each_cell([&](uint32_t, size_t, const CellValue&) { ++count; });
            w.u32(count);
            tab.store.for_each_cell([&](uint32_t c, size_t r, const CellValue& v) {
                w.u32(c);
                w.u32(static_cast<uint32_t>(r));
                if (std::holds_alternative<double>(v)) { w.u8(1); w.f64(std::get<double>(v)); }
                else { w.u8(2); w.str(std::get<std::string>(v)); }
            });
        }
        w.u32(static_cast<uint32_t>(formulas_.size()));
        for (const auto& [k, v] : formulas_) { w.str(k); w.str(v); }

        // Added in 4.0; older versions ignore what follows the formulas
        w.u32(static_cast<uint32_t>(formats_.size()));
        for (const auto& [k, f] : formats_) {
            w.str(k);
            w.u8(static_cast<uint8_t>(f.kind));
            w.u8(f.decimal_places);
            w.u8(static_cast<uint8_t>(f.currency_symbol));
        }
        w.props(props_);
        return w.take();
    }

    bool deserialize_raw(std::span<const uint8_t> data) override {
        bos::core::ByteReader in(data);
        if (in.magic("BOS_SHT1")) return false; // Written empty by bos-cli 1.0: there is nothing to restore
        uint32_t sheets = 0, active = 0;
        if (!in.magic("BOS_WB01") || !in.u32(sheets) || !in.u32(active) || sheets == 0 || sheets > 4096) return false;

        WorkbookStore wb;
        for (uint32_t s = 0; s < sheets; ++s) {
            std::string name;
            uint32_t cells = 0;
            if (!in.str(name) || !in.u32(cells)) return false;
            if (s == 0) wb.sheet_at(0).name = std::move(name);
            else (void)wb.add_sheet(std::move(name));
            auto& st = wb.sheet_at(s).store;
            for (uint32_t i = 0; i < cells; ++i) {
                uint32_t c = 0, r = 0;
                uint8_t tag = 0;
                double d = 0.0;
                std::string text;
                if (!in.u32(c) || !in.u32(r) || !in.u8(tag)) return false;
                if (tag == 1 && in.f64(d)) st.set_number(c, r, d);
                else if (tag == 2 && in.str(text)) st.set_string(c, r, std::move(text));
                else return false;
            }
        }

        uint32_t count = 0;
        std::unordered_map<std::string, std::string> formulas;
        if (!in.u32(count)) return false;
        for (uint32_t i = 0; i < count; ++i) {
            std::string k, v;
            if (!in.str(k) || !in.str(v)) return false;
            formulas.insert_or_assign(std::move(k), std::move(v));
        }

        std::unordered_map<std::string, CellNumberFormat> formats;
        bos::core::PropertyMap props;
        if (in.remaining() > 0) {
            if (!in.u32(count)) return false;
            for (uint32_t i = 0; i < count; ++i) {
                std::string k;
                uint8_t kind = 0, places = 0, symbol = 0;
                if (!in.str(k) || !in.u8(kind) || !in.u8(places) || !in.u8(symbol) || kind > static_cast<uint8_t>(NumberStyleKind::Fixed)) return false;
                formats[k] = {static_cast<NumberStyleKind>(kind), places, static_cast<char>(symbol)};
            }
            if (!in.props(props)) return false;
        }

        (void)wb.select_sheet(std::min<size_t>(active, sheets - 1));
        workbook_ = std::move(wb);
        formulas_ = std::move(formulas);
        formats_ = std::move(formats);
        props_ = std::move(props);
        return true;
    }

private:
    WorkbookStore workbook_;
    std::unordered_map<std::string, std::string> formulas_;
    std::unordered_map<std::string, CellNumberFormat> formats_;
    bos::core::PropertyMap props_;
};

} // namespace bos::sheets
