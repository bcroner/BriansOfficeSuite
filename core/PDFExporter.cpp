#include "PDFExporter.hpp"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace bos::core {

namespace {
std::string escape_pdf_string(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '(' || c == ')' || c == '\\') out.push_back('\\');
        if (c >= 32 && c <= 126) out.push_back(c);
    }
    return out;
}
} // namespace

bool PDFExporter::export_pdfa(const DocumentBase& doc, const std::filesystem::path& output_path) {
    auto raw = doc.serialize_raw();
    std::string preview;
    if (raw.size() > 16) {
        preview.assign(reinterpret_cast<const char*>(raw.data() + 16),
                       std::min<size_t>(raw.size() - 16, 120));
    } else {
        preview = "BriansOfficeSuite Document Export";
    }

    const std::string escaped = escape_pdf_string(preview);
    const std::string stream_content =
        "BT /F1 12 Tf 50 740 Td (" + escaped + ") Tj ET\n";

    std::vector<std::string> objects;
    objects.push_back("1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n");
    objects.push_back("2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n");
    objects.push_back("3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >> endobj\n");
    objects.push_back("4 0 obj << /Length " + std::to_string(stream_content.size()) + " >> stream\n" + stream_content + "endstream endobj\n");
    objects.push_back("5 0 obj << /Type /Font /Subtype /Type1 /BaseFont /Helvetica >> endobj\n");

    std::ofstream out(output_path, std::ios::binary);
    if (!out) return false;

    out << "%PDF-1.4\n";
    std::vector<size_t> offsets(objects.size() + 1, 0);
    for (size_t i = 0; i < objects.size(); ++i) {
        offsets[i + 1] = static_cast<size_t>(out.tellp());
        out << objects[i];
    }

    const size_t xref_offset = static_cast<size_t>(out.tellp());
    out << "xref\n0 " << (objects.size() + 1) << "\n";
    out << "0000000000 65535 f \n";
    for (size_t i = 1; i <= objects.size(); ++i) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%010zu 00000 n \n", offsets[i]);
        out << buf;
    }

    out << "trailer << /Size " << (objects.size() + 1) << " /Root 1 0 R >>\n";
    out << "startxref\n" << xref_offset << "\n%%EOF\n";
    return out.good();
}

} // namespace bos::core
