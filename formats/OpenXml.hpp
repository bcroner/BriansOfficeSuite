#pragma once
#include "WordEngine.hpp"
#include "WorkbookDocument.hpp"
#include <filesystem>

namespace bos::formats {

// Reads and writes Word (.docx) and Excel (.xlsx) files.
class OpenXml {
public:
    // Markdown structure becomes real Word headings, lists, tables and page breaks
    static bool export_docx(const bos::word::WordDocument& doc, const std::filesystem::path& path);
    static bool import_docx(const std::filesystem::path& path, bos::word::WordDocument& doc);

    // All tabs with values, formulas and number formats. Formulas that Excel does not
    // have (=SQL, =LINEST in its three-value form) are written as their current values.
    static bool export_xlsx(const bos::sheets::WorkbookDocument& wb, const std::filesystem::path& path);
    static bool import_xlsx(const std::filesystem::path& path, bos::sheets::WorkbookDocument& wb);
};

} // namespace bos::formats
