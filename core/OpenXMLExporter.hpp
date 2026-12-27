#pragma once
#include "ZipArchiveWriter.hpp"
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include <filesystem>
#include <sstream>
#include <string>
#include <variant>

namespace bos::core {

class OpenXMLExporter {
public:
    static std::string escape_xml(std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                default: out.push_back(c); break;
            }
        }
        return out;
    }

    static bool export_docx(const bos::word::WordDocument& doc, const std::filesystem::path& path) {
        ZipArchiveWriter zip;
        zip.add_file("[Content_Types].xml",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Types xmlns=\"http://openxmlformats.org\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
            "</Types>");
        zip.add_file("_rels/.rels",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Relationships xmlns=\"http://openxmlformats.org\">"
            "<Relationship Id=\"rId1\" Type=\"http://openxmlformats.org\" Target=\"word/document.xml\"/>"
            "</Relationships>");

        const std::string body_xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:document xmlns:w=\"http://openxmlformats.org\">"
            "<w:body><w:p><w:r><w:t>" + escape_xml(doc.buffer().str()) + "</w:t></w:r></w:p></w:body>"
            "</w:document>";
        zip.add_file("word/document.xml", body_xml);
        return zip.write_to_file(path);
    }

    static bool export_xlsx(const bos::sheets::ColumnStore& sheet,
                            size_t max_rows,
                            uint32_t max_cols,
                            const std::filesystem::path& path) {
        ZipArchiveWriter zip;
        zip.add_file("[Content_Types].xml",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Types xmlns=\"http://openxmlformats.org\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
            "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
            "</Types>");
        zip.add_file("_rels/.rels",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Relationships xmlns=\"http://openxmlformats.org\">"
            "<Relationship Id=\"rId1\" Type=\"http://openxmlformats.org\" Target=\"xl/workbook.xml\"/>"
            "</Relationships>");
        zip.add_file("xl/workbook.xml",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<workbook xmlns=\"http://openxmlformats.org\">"
            "<sheets><sheet name=\"Sheet1\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>");

        std::ostringstream ss;
        ss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
           << "<worksheet xmlns=\"http://openxmlformats.org\"><sheetData>";

        for (size_t r = 0; r < max_rows; ++r) {
            ss << "<row r=\"" << (r + 1) << "\">";
            for (uint32_t c = 0; c < max_cols; ++c) {
                auto val = sheet.get_cell(c, r);
                if (std::holds_alternative<double>(val)) {
                    ss << "<c><v>" << std::get<double>(val) << "</v></c>";
                } else if (std::holds_alternative<std::string>(val)) {
                    ss << "<c t=\"inlineStr\"><v>" << escape_xml(std::get<std::string>(val)) << "</v></c>";
                } else {
                    ss << "<c></c>";
                }
            }
            ss << "</row>";
        }

        ss << "</sheetData></worksheet>";
        zip.add_file("xl/worksheets/sheet1.xml", ss.str());
        return zip.write_to_file(path);
    }
};

} // namespace bos::core
