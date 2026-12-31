#include "PDFExporter.hpp"
#include "FontMetrics.hpp"
#include "MarkdownBlocks.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>

namespace bos::formats {

using bos::core::FontMetrics;

namespace {

std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", static_cast<double>(v));
    return b;
}

// UTF-8 to an escaped PDF string in WinAnsiEncoding
std::string pdf_string(std::string_view s) {
    static constexpr std::pair<uint32_t, uint8_t> kExtra[] = {{0x20AC, 0x80}, {0x201A, 0x82}, {0x0192, 0x83}, {0x201E, 0x84}, {0x2026, 0x85}, {0x2020, 0x86}, {0x2021, 0x87}, {0x02C6, 0x88},
        {0x2030, 0x89}, {0x0160, 0x8A}, {0x2039, 0x8B}, {0x0152, 0x8C}, {0x017D, 0x8E}, {0x2018, 0x91}, {0x2019, 0x92}, {0x201C, 0x93}, {0x201D, 0x94}, {0x2022, 0x95}, {0x2013, 0x96},
        {0x2014, 0x97}, {0x02DC, 0x98}, {0x2122, 0x99}, {0x0161, 0x9A}, {0x203A, 0x9B}, {0x0153, 0x9C}, {0x017E, 0x9E}, {0x0178, 0x9F}};
    std::string out = "(";
    for (size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        const int len = b < 0x80 ? 1 : b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : 2;
        uint32_t cp = len == 1 ? b : b & (0xFFU >> (len + 1));
        for (int k = 1; k < len && i + static_cast<size_t>(k) < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + static_cast<size_t>(k)]) & 0x3FU);
        i += static_cast<size_t>(len);
        uint32_t code = cp;
        if (cp >= 0x80 && !(cp >= 0xA0 && cp <= 0xFF)) {
            code = '?';
            for (const auto& [u, w] : kExtra) if (u == cp) code = w;
        }
        if (code == '\t') code = ' ';
        if (code < 0x20) continue;
        if (code == '(' || code == ')' || code == '\\') { out.push_back('\\'); out.push_back(static_cast<char>(code)); }
        else if (code < 0x7F) out.push_back(static_cast<char>(code));
        else { char oct[16]; std::snprintf(oct, sizeof(oct), "\\%03o", code & 0xFFU); out += oct; }
    }
    return out + ")";
}

class PdfFile {
public:
    void add_page(float w, float h, std::string content) { pages_.push_back({w, h, std::move(content)}); }

    bool write(const std::filesystem::path& path, std::string_view title) {
        static constexpr const char* kFonts[] = {"Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique", "Courier"};
        std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
        std::vector<size_t> offsets;
        const auto object = [&](const std::string& body) {
            offsets.push_back(out.size());
            out += std::to_string(offsets.size()) + " 0 obj\n" + body + "\nendobj\n";
        };
        const size_t first_page = 9; // 1 catalog, 2 page tree, 3-7 fonts, 8 info
        std::string kids;
        for (size_t i = 0; i < pages_.size(); ++i) kids += std::to_string(first_page + i * 2) + " 0 R ";
        object("<< /Type /Catalog /Pages 2 0 R >>");
        object("<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(pages_.size()) + " >>");
        std::string resources = "<< /Font << ";
        for (int i = 0; i < 5; ++i) {
            object(std::string("<< /Type /Font /Subtype /Type1 /BaseFont /") + kFonts[i] + " /Encoding /WinAnsiEncoding >>");
            resources += "/F" + std::to_string(i + 1) + " " + std::to_string(i + 3) + " 0 R ";
        }
        resources += ">> >>";
        object("<< /Title " + pdf_string(title) + " /Producer (BriansOfficeSuite) >>");
        for (size_t i = 0; i < pages_.size(); ++i) {
            const auto& p = pages_[i];
            object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + num(p.w) + " " + num(p.h) + "] /Resources " + resources + " /Contents " + std::to_string(first_page + i * 2 + 1) + " 0 R >>");
            object("<< /Length " + std::to_string(p.content.size()) + " >>\nstream\n" + p.content + "\nendstream");
        }
        const size_t xref = out.size();
        out += "xref\n0 " + std::to_string(offsets.size() + 1) + "\n0000000000 65535 f \n";
        for (size_t o : offsets) { char l[32]; std::snprintf(l, sizeof(l), "%010zu 00000 n \n", o); out += l; }
        out += "trailer\n<< /Size " + std::to_string(offsets.size() + 1) + " /Root 1 0 R /Info 8 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        f.write(out.data(), static_cast<std::streamsize>(out.size()));
        f.close();
        return !f.fail();
    }

private:
    struct Page { float w, h; std::string content; };
    std::vector<Page> pages_;
};

// Flows document blocks down US Letter pages
class WordLayout {
public:
    explicit WordLayout(PdfFile& pdf) : pdf_(pdf) {}

    void run(const std::vector<TextBlock>& blocks) {
        for (const auto& b : blocks) {
            switch (b.kind) {
                case TextBlock::Kind::Heading: {
                    static constexpr float kSizes[] = {20, 16, 14, 12, 11, 11};
                    const float size = kSizes[std::clamp(b.level, 1, 6) - 1];
                    if (y_ < kTop) y_ -= size * 0.6f;
                    need(size * 1.3f + 30); // Keep a heading with the text after it
                    auto runs = MarkdownBlocks::runs(b.text);
                    for (auto& r : runs) r.bold = true;
                    flow(runs, size, kLeft, kRight - kLeft);
                    y_ -= 4;
                    break;
                }
                case TextBlock::Kind::Bullet:
                case TextBlock::Kind::Ordered: {
                    const float x = kLeft + 14 + 18 * static_cast<float>(b.level);
                    need(kBody * 1.4f);
                    const std::string mark = b.kind == TextBlock::Kind::Bullet ? "\xE2\x80\xA2" : std::to_string(b.number) + ".";
                    put(x - 4 - FontMetrics::text_width(mark, kBody, false), y_ - kBody, mark, kBody, 1);
                    flow(MarkdownBlocks::runs(b.text), kBody, x, kRight - x);
                    break;
                }
                case TextBlock::Kind::Quote: {
                    auto runs = MarkdownBlocks::runs(b.text);
                    for (auto& r : runs) r.italic = true;
                    flow(runs, kBody, kLeft + 24, kRight - kLeft - 48);
                    break;
                }
                case TextBlock::Kind::Code: {
                    const size_t chars = static_cast<size_t>((kRight - kLeft - 12) / (9 * 0.6f));
                    std::string_view rest = b.text;
                    do {
                        need(12);
                        put(kLeft + 6, y_ - 9, std::string(rest.substr(0, chars)), 9, 5);
                        rest.remove_prefix(std::min(chars, rest.size()));
                        y_ -= 12;
                    } while (!rest.empty());
                    break;
                }
                case TextBlock::Kind::Table: table(b.table); break;
                case TextBlock::Kind::PageBreak: finish_page(); break;
                case TextBlock::Kind::Paragraph:
                    if (b.text.empty()) y_ -= kBody * 0.8f;
                    else flow(MarkdownBlocks::runs(b.text), kBody, kLeft, kRight - kLeft);
                    break;
            }
        }
        finish_page();
        for (size_t i = 0; i < pages_.size(); ++i) {
            const std::string n = std::to_string(i + 1) + " / " + std::to_string(pages_.size());
            content_ = std::move(pages_[i]);
            put(306 - FontMetrics::text_width(n, 9, false) / 2, 30, n, 9, 1);
            pdf_.add_page(612, 792, std::move(content_));
            content_.clear();
        }
    }

private:
    void put(float x, float y, const std::string& t, float size, int font) {
        content_ += "BT /F" + std::to_string(font) + " " + num(size) + " Tf " + num(x) + " " + num(y) + " Td " + pdf_string(t) + " Tj ET\n";
    }
    void need(float h) { if (y_ - h < kBottom) finish_page(); }
    void finish_page() {
        if (content_.empty() && !pages_.empty() && y_ == kTop) return; // Nothing was written yet
        pages_.push_back(std::move(content_));
        content_.clear();
        y_ = kTop;
    }

    static float run_width(const TextRun& r, std::string_view t, float size) {
        if (r.code) return static_cast<float>(std::count_if(t.begin(), t.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; })) * size * 0.6f;
        return FontMetrics::text_width(t, size, r.bold);
    }
    static int font_of(const TextRun& r) { return r.code ? 5 : 1 + (r.bold ? 1 : 0) + (r.italic ? 2 : 0); }

    // Lines of runs that fit into `width`
    static std::vector<std::vector<TextRun>> break_lines(const std::vector<TextRun>& runs, float size, float width) {
        std::vector<std::vector<TextRun>> lines(1);
        float used = 0;
        for (const auto& r : runs) {
            size_t pos = 0;
            while (pos < r.text.size()) {
                size_t end = r.text.find(' ', pos);
                end = end == std::string::npos ? r.text.size() : end + 1; // A word keeps its following space
                std::string word = r.text.substr(pos, end - pos);
                pos = end;
                const float bare = run_width(r, word.ends_with(' ') ? std::string_view(word).substr(0, word.size() - 1) : word, size);
                if (used > 0 && used + bare > width) { lines.emplace_back(); used = 0; }
                while (used == 0 && run_width(r, word, size) > width && word.size() > 1) { // Longer than a line
                    size_t n = word.size() - 1;
                    while (n > 1 && ((static_cast<unsigned char>(word[n]) & 0xC0U) == 0x80U || run_width(r, std::string_view(word).substr(0, n), size) > width)) --n;
                    TextRun part = r;
                    part.text = word.substr(0, n);
                    lines.back().push_back(std::move(part));
                    lines.emplace_back();
                    word.erase(0, n);
                }
                if (word.empty()) continue;
                TextRun piece = r;
                piece.text = word;
                used += run_width(r, word, size);
                auto& line = lines.back();
                if (!line.empty() && font_of(line.back()) == font_of(piece)) line.back().text += word;
                else line.push_back(std::move(piece));
            }
        }
        return lines;
    }

    void put_line(const std::vector<TextRun>& line, float x, float y, float size) {
        for (const auto& r : line) {
            put(x, y, r.text, size, font_of(r));
            x += run_width(r, r.text, size);
        }
    }

    void flow(const std::vector<TextRun>& runs, float size, float x, float width) {
        for (const auto& line : break_lines(runs, size, width)) {
            need(size * 1.4f);
            put_line(line, x, y_ - size, size);
            y_ -= size * 1.4f;
        }
    }

    void table(const bos::word::MarkdownTable& t) {
        const size_t cols = std::max<size_t>(1, t.headers.size());
        const float cw = (kRight - kLeft) / static_cast<float>(cols);
        y_ -= 4;
        const auto row = [&](const std::vector<std::string>& cells, bool head) {
            std::vector<std::vector<std::vector<TextRun>>> wrapped;
            size_t tallest = 1;
            for (size_t c = 0; c < cols; ++c) {
                auto runs = MarkdownBlocks::runs(c < cells.size() ? cells[c] : "");
                if (head) for (auto& r : runs) r.bold = true;
                wrapped.push_back(break_lines(runs, 10, cw - 10));
                tallest = std::max(tallest, wrapped.back().size());
            }
            const size_t per_page = static_cast<size_t>((kTop - kBottom - 8) / 13);
            for (size_t from = 0; from < tallest; from += per_page) { // A row taller than a page is split
                const size_t count = std::min(per_page, tallest - from);
                const float h = static_cast<float>(count) * 13 + 7;
                need(h);
                for (size_t c = 0; c < cols; ++c) {
                    const float x = kLeft + cw * static_cast<float>(c);
                    if (head) content_ += "0.92 g " + num(x) + " " + num(y_ - h) + " " + num(cw) + " " + num(h) + " re f 0 g\n";
                    content_ += "0.6 G 0.5 w " + num(x) + " " + num(y_ - h) + " " + num(cw) + " " + num(h) + " re S 0 G\n";
                    for (size_t l = from; l < std::min(from + count, wrapped[c].size()); ++l) put_line(wrapped[c][l], x + 5, y_ - 13 - static_cast<float>(l - from) * 13, 10);
                }
                y_ -= h;
            }
        };
        row(t.headers, true);
        for (const auto& r : t.rows) row(r, false);
        y_ -= 8;
    }

    static constexpr float kLeft = 54, kRight = 558, kTop = 738, kBottom = 54, kBody = 11;
    PdfFile& pdf_;
    std::vector<std::string> pages_;
    std::string content_;
    float y_{kTop};
};

} // namespace

bool PDFExporter::export_word(std::string_view title, std::string_view markdown, const std::filesystem::path& path) {
    PdfFile pdf;
    WordLayout(pdf).run(MarkdownBlocks::parse(markdown));
    return pdf.write(path, title);
}

bool PDFExporter::export_slides(const bos::slides::SlideDeckDocument& deck, const std::vector<bos::slides::SlideStyle>& styles, const std::filesystem::path& path) {
    using Kind = bos::slides::SceneShape::Kind;
    PdfFile pdf;
    constexpr float k = 0.75f; // 1280x720 becomes 960x540 points
    if (deck.slides().empty()) pdf.add_page(960, 540, "");
    for (size_t i = 0; i < deck.slides().size(); ++i) {
        const auto st = i < styles.size() ? styles[i] : bos::slides::SlideStyle{};
        std::string c = num(k) + " 0 0 " + num(-k) + " 0 " + num(st.height * k) + " cm\n"; // y grows downwards, as in the app
        const auto color = [](uint32_t argb, const char* op) {
            const auto part = [&](int s) { return num(static_cast<float>((argb >> s) & 0xFFU) / 255.0f) + " "; };
            return part(16) + part(8) + part(0) + op + " ";
        };
        for (const auto& s : bos::slides::SlideScene::build(deck.slides()[i], st, FontMetrics::text_width)) {
            const std::string box = num(s.x) + " " + num(s.y) + " " + num(s.w) + " " + num(s.h) + " re ";
            switch (s.kind) {
                case Kind::FillRect: c += color(s.argb, "rg") + box + "f\n"; break;
                case Kind::StrokeRect: c += color(s.argb, "RG") + num(s.size) + " w " + box + "S\n"; break;
                case Kind::Line: c += color(s.argb, "RG") + num(s.size) + " w " + num(s.x) + " " + num(s.y) + " m " + num(s.w) + " " + num(s.h) + " l S\n"; break;
                case Kind::Polygon:
                    c += color(s.argb, "rg");
                    for (size_t p = 0; p < s.points.size(); ++p) c += num(s.points[p].x) + " " + num(s.points[p].y) + (p == 0 ? " m " : " l ");
                    c += "h f\n";
                    break;
                case Kind::Text:
                    c += "BT " + color(s.argb, "rg") + "/F" + (s.bold ? "2 " : "1 ") + num(s.size) + " Tf 1 0 0 -1 " + num(s.x) + " " + num(s.y + s.size * 0.86f) + " Tm " + pdf_string(s.text) + " Tj ET\n";
                    break;
            }
        }
        pdf.add_page(st.width * k, st.height * k, std::move(c));
    }
    return pdf.write(path, deck.slides().empty() ? "Presentation" : deck.slides()[0].title);
}

} // namespace bos::formats
