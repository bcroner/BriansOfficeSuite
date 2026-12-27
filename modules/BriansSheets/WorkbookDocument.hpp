#pragma once
#include "ColumnStore.hpp"
#include "../../core/DocumentBase.hpp"
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace bos::sheets {

// DocumentBase wrapper around WorkbookStore + formula map for IGDC (.bos) persistence
class WorkbookDocument : public bos::core::DocumentBase {
public:
    explicit WorkbookDocument(std::string title = "Untitled Workbook")
        : bos::core::DocumentBase(bos::core::DocumentType::Sheets, std::move(title)) {}

    WorkbookStore& workbook() noexcept { return workbook_; }
    [[nodiscard]] const WorkbookStore& workbook() const noexcept { return workbook_; }

    std::unordered_map<std::string, std::string>& formulas() noexcept { return formulas_; }
    [[nodiscard]] const std::unordered_map<std::string, std::string>& formulas() const noexcept { return formulas_; }

    [[nodiscard]] std::vector<uint8_t> serialize() const override {
        std::vector<uint8_t> out;
        out.insert(out.end(), {'B', 'O', 'S', '_', 'W', 'B', '0', '1'});

        write_u32(out, static_cast<uint32_t>(workbook_.sheet_count()));
        write_u32(out, static_cast<uint32_t>(workbook_.active_index()));

        for (const auto& tab : workbook_.sheets()) {
            write_str(out, tab.name);
            const auto& st = tab.store;
            const uint32_t cols = static_cast<uint32_t>(st.column_count());
            write_u32(out, cols);

            for (uint32_t c = 0; c < cols; ++c) {
                const size_t rows = st.row_count(c);
                write_u32(out, static_cast<uint32_t>(rows));
                for (size_t r = 0; r < rows; ++r) {
                    const auto cell = st.get_cell(c, r);
                    if (std::holds_alternative<double>(cell)) {
                        out.push_back(1);
                        write_f64(out, std::get<double>(cell));
                    } else if (std::holds_alternative<std::string>(cell)) {
                        out.push_back(2);
                        write_str(out, std::get<std::string>(cell));
                    } else {
                        out.push_back(0);
                    }
                }
            }
        }

        write_u32(out, static_cast<uint32_t>(formulas_.size()));
        for (const auto& [k, v] : formulas_) {
            write_str(out, k);
            write_str(out, v);
        }
        return out;
    }

    bool deserialize(const std::vector<uint8_t>& data) override {
        if (data.size() < 16 || std::memcmp(data.data(), "BOS_WB01", 8) != 0) return false;
        size_t off = 8;

        uint32_t sheet_cnt = 0;
        uint32_t active_idx = 0;
        if (!read_u32(data, off, sheet_cnt) || !read_u32(data, off, active_idx)) return false;
        if (sheet_cnt == 0 || sheet_cnt > 256) return false;

        WorkbookStore loaded_wb;
        for (uint32_t s = 0; s < sheet_cnt; ++s) {
            std::string name;
            if (!read_str(data, off, name)) return false;
            if (s == 0) {
                loaded_wb.active_sheet().name = std::move(name);
            } else {
                (void)loaded_wb.add_sheet(std::move(name));
            }

            uint32_t cols = 0;
            if (!read_u32(data, off, cols) || cols > 4096) return false;
            auto& st = loaded_wb.active_sheet().store;

            for (uint32_t c = 0; c < cols; ++c) {
                uint32_t rows = 0;
                if (!read_u32(data, off, rows) || rows > 1000000) return false;
                for (uint32_t r = 0; r < rows; ++r) {
                    if (off >= data.size()) return false;
                    const uint8_t tag = data[off++];
                    if (tag == 1) {
                        double d = 0.0;
                        if (!read_f64(data, off, d)) return false;
                        st.set_number(c, r, d);
                    } else if (tag == 2) {
                        std::string sv;
                        if (!read_str(data, off, sv)) return false;
                        st.set_string(c, r, std::move(sv));
                    }
                }
            }
        }

        uint32_t f_cnt = 0;
        if (!read_u32(data, off, f_cnt) || f_cnt > 100000) return false;
        std::unordered_map<std::string, std::string> loaded_formulas;
        for (uint32_t i = 0; i < f_cnt; ++i) {
            std::string k, v;
            if (!read_str(data, off, k) || !read_str(data, off, v)) return false;
            loaded_formulas.emplace(std::move(k), std::move(v));
        }

        (void)loaded_wb.select_sheet(std::min<size_t>(active_idx, sheet_cnt - 1));
        workbook_ = std::move(loaded_wb);
        formulas_ = std::move(loaded_formulas);
        return true;
    }

private:
    static void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
        const size_t pos = buf.size();
        buf.resize(pos + 4);
        std::memcpy(buf.data() + pos, &v, 4);
    }

    static void write_f64(std::vector<uint8_t>& buf, double v) {
        const size_t pos = buf.size();
        buf.resize(pos + 8);
        std::memcpy(buf.data() + pos, &v, 8);
    }

    static void write_str(std::vector<uint8_t>& buf, std::string_view sv) {
        write_u32(buf, static_cast<uint32_t>(sv.size()));
        buf.insert(buf.end(), sv.begin(), sv.end());
    }

    static bool read_u32(const std::vector<uint8_t>& buf, size_t& off, uint32_t& out) {
        if (off + 4 > buf.size()) return false;
        std::memcpy(&out, buf.data() + off, 4);
        off += 4;
        return true;
    }

    static bool read_f64(const std::vector<uint8_t>& buf, size_t& off, double& out) {
        if (off + 8 > buf.size()) return false;
        std::memcpy(&out, buf.data() + off, 8);
        off += 8;
        return true;
    }

    static bool read_str(const std::vector<uint8_t>& buf, size_t& off, std::string& out) {
        uint32_t len = 0;
        if (!read_u32(buf, off, len) || off + len > buf.size()) return false;
        out.assign(reinterpret_cast<const char*>(buf.data() + off), len);
        off += len;
        return true;
    }

    WorkbookStore workbook_;
    std::unordered_map<std::string, std::string> formulas_;
};

} // namespace bos::sheets
