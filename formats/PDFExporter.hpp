#pragma once
#include "SlideScene.hpp"
#include <filesystem>
#include <string_view>
#include <vector>

namespace bos::formats {

// Writes PDF 1.4 files without external libraries. Text uses the standard Helvetica
// and Courier fonts, which cover Western European characters; others print as "?".
class PDFExporter {
public:
    // A BriansWord document: headings, lists, tables, code, wrapped lines, page numbers
    static bool export_word(std::string_view title, std::string_view markdown, const std::filesystem::path& path);
    // One page per slide, drawn exactly like in the app
    static bool export_slides(const bos::slides::SlideDeckDocument& deck, const std::vector<bos::slides::SlideStyle>& styles, const std::filesystem::path& path);
};

} // namespace bos::formats
