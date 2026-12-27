#pragma once
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include "../modules/BriansSlides/SlideDeck.hpp"
#include "../modules/BriansWord/MarkdownTable.hpp"
#include "../modules/BriansSlides/MermaidLayout.hpp"
#include "DocumentBase.hpp"
#include <filesystem>

namespace bos::core {
class PDFExporter {
public:

    // Exports a BriansWord document to PDF 1.4 with vector grid rendering for Markdown pipe tables
    static bool export_word_markdown_pdf(std::string_view title,
                                         std::string_view body_text,
                                         const std::filesystem::path& filepath) {
        std::ofstream out(filepath, std::ios::binary);
        if (!out) return false;

        std::string stream;
        float cursor_y = 740.0f;
        stream += "BT /F1 18 Tf 54 " + std::to_string(cursor_y) + " Td (" + escape_pdf_str(title) + ") Tj ET\n";
        cursor_y -= 28.0f;

        const auto tables = bos::word::MarkdownTableParser::parse_tables(body_text);
        std::vector<std::string_view> lines;
        size_t pos = 0;
        while (pos <= body_text.size()) {
            const size_t nl = body_text.find('\n', pos);
            if (nl == std::string_view::npos) {
                lines.push_back(body_text.substr(pos));
                break;
            }
            lines.push_back(body_text.substr(pos, nl - pos));
            pos = nl + 1;
        }

        size_t line_idx = 0;
        size_t tbl_idx = 0;
        while (line_idx < lines.size()) {
            if (tbl_idx < tables.size() && line_idx == tables[tbl_idx].start_line) {
                const auto& tbl = tables[tbl_idx];
                const size_t cols = std::max<size_t>(1, tbl.headers.size());
                const float col_w = 500.0f / static_cast<float>(cols);
                const float row_h = 22.0f;

                // Header row box + text
                for (size_t c = 0; c < cols; ++c) {
                    const float x = 54.0f + static_cast<float>(c) * col_w;
                    stream += std::to_string(x) + " " + std::to_string(cursor_y - row_h) + " " +
                              std::to_string(col_w) + " " + std::to_string(row_h) + " re S\n";
                    stream += "BT /F1 10 Tf " + std::to_string(x + 5.0f) + " " + std::to_string(cursor_y - 15.0f) +
                              " Td (" + escape_pdf_str(tbl.headers[c]) + ") Tj ET\n";
                }
                cursor_y -= row_h;

                // Data rows
                for (const auto& r_cells : tbl.rows) {
                    for (size_t c = 0; c < cols; ++c) {
                        const float x = 54.0f + static_cast<float>(c) * col_w;
                        const std::string val = (c < r_cells.size()) ? r_cells[c] : "";
                        stream += std::to_string(x) + " " + std::to_string(cursor_y - row_h) + " " +
                                  std::to_string(col_w) + " " + std::to_string(row_h) + " re S\n";
                        stream += "BT /F1 10 Tf " + std::to_string(x + 5.0f) + " " + std::to_string(cursor_y - 15.0f) +
                                  " Td (" + escape_pdf_str(val) + ") Tj ET\n";
                    }
                    cursor_y -= row_h;
                }
                cursor_y -= 10.0f;
                line_idx = tbl.end_line + 1;
                ++tbl_idx;
                continue;
            }

            if (!lines[line_idx].empty()) {
                stream += "BT /F1 11 Tf 54 " + std::to_string(cursor_y) + " Td (" +
                          escape_pdf_str(lines[line_idx]) + ") Tj ET\n";
                cursor_y -= 16.0f;
            }
            ++line_idx;
        }

        std::vector<size_t> offsets(5, 0);
        auto write_obj = [&](size_t id, const std::string& body) {
            offsets[id] = static_cast<size_t>(out.tellp());
            out << id << " 0 obj\n" << body << "\nendobj\n";
        };

        out << "%PDF-1.4\n";
        write_obj(1, "<< /Type /Catalog /Pages 2 0 R >>");
        write_obj(2, "<< /Type /Pages /Kids [4 0 R] /Count 1 >>");
        write_obj(3, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
        write_obj(4, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
                     "/Resources << /Font << /F1 3 0 R >> >> /Contents 5 0 R >>");
        offsets.resize(6, 0);
        write_obj(5, "<< /Length " + std::to_string(stream.size()) + " >>\nstream\n" + stream + "endstream");

        const size_t xref_pos = static_cast<size_t>(out.tellp());
        out << "xref\n0 6\n0000000000 65535 f \n";
        for (size_t id = 1; id <= 5; ++id) {
            char line[32];
            std::snprintf(line, sizeof(line), "%010zu 00000 n \n", offsets[id]);
            out << line;
        }
        out << "trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n" << xref_pos << "\n%%EOF\n";
        return out.good();
    }

    // Exports a multi-page landscape PDF (one PDF page per slide, vector shapes + Mermaid labels)
    static bool export_slides_pdf(const bos::slides::SlideDeckDocument& deck,
                                  const std::filesystem::path& filepath) {
        std::ofstream out(filepath, std::ios::binary);
        if (!out) return false;

        const auto& deck_slides = deck.slides();
        const size_t page_count = std::max<size_t>(1, deck_slides.size());

        std::vector<size_t> offsets;
        auto write_obj = [&](size_t id, const std::string& body) {
            if (offsets.size() <= id) offsets.resize(id + 1, 0);
            offsets[id] = static_cast<size_t>(out.tellp());
            out << id << " 0 obj\n" << body << "\nendobj\n";
        };

        out << "%PDF-1.4\n";
        // Obj 1: Catalog, Obj 2: Pages, Obj 3: Helvetica Font
        write_obj(1, "<< /Type /Catalog /Pages 2 0 R >>");

        std::string kids_refs;
        for (size_t i = 0; i < page_count; ++i) {
            const size_t page_obj_id = 4 + i * 2;
            if (i > 0) kids_refs += " ";
            kids_refs += std::to_string(page_obj_id) + " 0 R";
        }
        write_obj(2, "<< /Type /Pages /Kids [" + kids_refs + "] /Count " + std::to_string(page_count) + " >>");
        write_obj(3, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");

        for (size_t i = 0; i < page_count; ++i) {
            const size_t page_obj_id = 4 + i * 2;
            const size_t stream_obj_id = 5 + i * 2;

            std::string stream;
            if (i < deck_slides.size()) {
                const auto& slide = deck_slides[i];
                stream += "BT /F1 20 Tf 48 540 Td (" + escape_pdf_str(slide.title) + ") Tj ET\n";
                for (const auto& el : slide.elements) {
                    const float px = 48.0f + el.position.x * 0.55f;
                    const float py = 500.0f - el.position.y * 0.55f;
                    if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                        const auto scene = bos::slides::MermaidLayoutEngine::layout_flowchart(el.content, el.position);
                        for (const auto& node : scene.nodes) {
                            const float nx = 48.0f + node.position.x * 0.55f;
                            const float ny = 500.0f - node.position.y * 0.55f;
                            stream += std::to_string(nx) + " " + std::to_string(ny - 24.0f) + " 110 28 re S\n";
                            stream += "BT /F1 10 Tf " + std::to_string(nx + 6.0f) + " " + std::to_string(ny - 14.0f) +
                                      " Td (" + escape_pdf_str(node.label) + ") Tj ET\n";
                        }
                    } else {
                        stream += std::to_string(px) + " " + std::to_string(py - 30.0f) + " 160 32 re S\n";
                        stream += "BT /F1 11 Tf " + std::to_string(px + 6.0f) + " " + std::to_string(py - 18.0f) +
                                  " Td (" + escape_pdf_str(el.content) + ") Tj ET\n";
                    }
                }
            } else {
                stream += "BT /F1 18 Tf 48 540 Td (Empty Presentation) Tj ET\n";
            }

            write_obj(page_obj_id,
                      "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 792 612] "
                      "/Resources << /Font << /F1 3 0 R >> >> /Contents " +
                      std::to_string(stream_obj_id) + " 0 R >>");
            write_obj(stream_obj_id,
                      "<< /Length " + std::to_string(stream.size()) + " >>\nstream\n" + stream + "endstream");
        }

        const size_t xref_pos = static_cast<size_t>(out.tellp());
        out << "xref\n0 " << offsets.size() << "\n";
        out << "0000000000 65535 f \n";
        for (size_t id = 1; id < offsets.size(); ++id) {
            char line[32];
            std::snprintf(line, sizeof(line), "%010zu 00000 n \n", offsets[id]);
            out << line;
        }
        out << "trailer\n<< /Size " << offsets.size() << " /Root 1 0 R >>\n";
        out << "startxref\n" << xref_pos << "\n%%EOF\n";
        return out.good();
    }
    static std::string escape_pdf_str(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (char c : sv) {
            if (c == '(' || c == ')' || c == '\\') out.push_back('\\');
            if (c >= 0x20 && c <= 0x7E) out.push_back(c);
        }
        return out;
    }
    static bool export_pdfa(const DocumentBase& doc, const std::filesystem::path& output_path);
};
} // namespace bos::core
