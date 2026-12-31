#include "CsvCodec.hpp"
#include "FormulaEngine.hpp"
#include "OpenXml.hpp"
#include "PDFExporter.hpp"
#include "SlideProperties.hpp"
#include "XmlScanner.hpp"
#include "ZipArchiveReader.hpp"
#include "ZipArchiveWriter.hpp"
#include "check.hpp"
#include <fstream>
#include <iterator>
#include <regex>
using bos::formats::OpenXml;

namespace {
std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
} // namespace

TEST(docx_round_trip) {
    const std::string text = "# Title & <more>\n\nA **bold** word, *italic* too and a tab\there.\n- one\n  - nested\n- two\n1. first\n2. second\n> quoted\n\n| A | B |\n| --- | --- |\n| 1 | x y |\n\n```\ncode  line\n```\n---\nAfter \xE2\x82\xAC the break";
    bos::word::WordDocument a(text), b;
    const auto f = temp_file("a.docx");
    CHECK(OpenXml::export_docx(a, f));
    CHECK(OpenXml::import_docx(f, b));
    CHECK_EQ(b.buffer().str(), text);
}

TEST(docx_from_word_itself) {
    // Runs split in odd places, a tracked deletion, a text box name and entities, as Word writes them
    bos::core::ZipArchiveWriter zip;
    zip.add_file("word/document.xml", "<?xml version=\"1.0\"?><w:document xmlns:w=\"x\"><w:body><w:p><w:pPr><w:pStyle w:val=\"berschrift1\"/></w:pPr><w:r><w:t>He</w:t></w:r><w:r><w:t>ad</w:t></w:r></w:p>"
        "<w:p><w:r><w:rPr><w:b/></w:rPr><w:t xml:space=\"preserve\">bold </w:t></w:r><w:r><w:rPr><w:b w:val=\"0\"/></w:rPr><w:t>&#8364; &amp; x</w:t></w:r><w:del><w:r><w:delText>gone</w:delText></w:r></w:del><w:r><w:tab/><w:t>y</w:t><w:br/><w:t>z</w:t></w:r></w:p></w:body></w:document>");
    zip.add_file("word/styles.xml", "<w:styles xmlns:w=\"x\"><w:style w:styleId=\"berschrift1\"><w:name w:val=\"heading 1\"/></w:style></w:styles>");
    const auto f = temp_file("w.docx");
    CHECK(zip.write_to_file(f));
    bos::word::WordDocument d;
    CHECK(OpenXml::import_docx(f, d));
    CHECK_EQ(d.buffer().str(), "# Head\n**bold** \xE2\x82\xAC & x\ty\nz");
}

TEST(xlsx_round_trip) {
    bos::sheets::WorkbookDocument a, b;
    auto& s = a.workbook().sheet_at(0);
    s.name = "Q1 & Q2";
    s.store.set_string(0, 0, " spaced <text> ");
    s.store.set_number(1, 1, 0.1 + 0.2);
    s.store.set_number(2, 1, 1234.5);
    s.store.set_string(3, 1, "TRUE");
    s.store.set_string(5, 9, "007");
    s.store.set_number(0, 2, 7);
    a.number_formats()["0:2:1"] = {bos::sheets::NumberStyleKind::Currency, 2, '$'};
    a.formulas()["0:0:2"] = "=IFS(B2<1,XLOOKUP(\"a\",A1:A2,B1:B2,7),TRUE,0)";
    (void)a.workbook().add_sheet("Second");
    a.workbook().sheet_at(1).store.set_number(30, 5, 42);
    const auto f = temp_file("a.xlsx");
    CHECK(OpenXml::export_xlsx(a, f));
    bos::core::ZipArchiveReader zip;
    CHECK(zip.open(f));
    CHECK(zip.extract_string("xl/worksheets/sheet1.xml").find("<f>_xlfn.IFS(B2&lt;1,_xlfn.XLOOKUP(&quot;a&quot;") != std::string::npos);
    CHECK(OpenXml::import_xlsx(f, b));
    CHECK_EQ(b.workbook().sheet_count(), size_t{2});
    CHECK_EQ(b.workbook().sheets()[0].name, "Q1 & Q2");
    for (const auto& [c, r] : {std::pair{0U, 0U}, std::pair{1U, 1U}, std::pair{2U, 1U}, std::pair{3U, 1U}, std::pair{5U, 9U}}) {
        CHECK(b.workbook().sheets()[0].store.get_cell(c, r) == a.workbook().sheets()[0].store.get_cell(c, r));
    }
    CHECK(b.workbook().sheets()[1].store.get_cell(30, 5) == bos::sheets::CellValue(42.0));
    CHECK_EQ(b.formulas()["0:0:2"], a.formulas()["0:0:2"]);
    CHECK(b.number_formats()["0:2:1"].kind == bos::sheets::NumberStyleKind::Currency);
}

TEST(xlsx_from_excel_itself) {
    // Sparse cells, shared strings with rich text, shared formulas, dates and a renamed part
    bos::core::ZipArchiveWriter zip;
    zip.add_file("xl/workbook.xml", "<workbook xmlns:r=\"r\"><sheets><sheet name=\"Data\" sheetId=\"4\" r:id=\"rId7\"/></sheets></workbook>");
    zip.add_file("xl/_rels/workbook.xml.rels", "<Relationships><Relationship Id=\"rId7\" Target=\"worksheets/blatt9.xml\"/></Relationships>");
    zip.add_file("xl/sharedStrings.xml", "<sst><si><t>plain</t></si><si><r><t>ri</t></r><r><rPr><b/></rPr><t>ch &amp;</t></r><rPh><t>no</t></rPh></si></sst>");
    zip.add_file("xl/styles.xml", "<styleSheet><numFmts><numFmt numFmtId=\"170\" formatCode=\"[$-409]d\\-mmm\\-yy;@\"/></numFmts><cellStyleXfs><xf numFmtId=\"9\"/></cellStyleXfs><cellXfs><xf numFmtId=\"0\"/><xf numFmtId=\"14\"/><xf numFmtId=\"170\"/><xf numFmtId=\"10\"/></cellXfs></styleSheet>");
    zip.add_file("xl/worksheets/blatt9.xml", "<worksheet><cols><col min=\"1\"/></cols><sheetData><row r=\"3\"><c r=\"B3\" t=\"s\"><v>1</v></c><c r=\"D3\" s=\"1\"><v>46387</v></c><c r=\"E3\" s=\"2\"><v>46387.5</v></c><c r=\"F3\" s=\"3\"><v>0.5</v></c><c r=\"G3\" t=\"b\"><v>1</v></c></row>"
        "<row r=\"5\"><c r=\"A5\"><f t=\"shared\" ref=\"A5:A6\" si=\"0\">B5*2</f><v>0</v></c></row><row r=\"6\"><c r=\"A6\"><f t=\"shared\" si=\"0\"/><v>0</v></c><c r=\"B6\"/></row></sheetData></worksheet>");
    const auto f = temp_file("e.xlsx");
    CHECK(zip.write_to_file(f));
    bos::sheets::WorkbookDocument d;
    CHECK(OpenXml::import_xlsx(f, d));
    const auto& st = d.workbook().sheets()[0].store;
    CHECK(st.get_cell(1, 2) == bos::sheets::CellValue(std::string("rich &")));
    CHECK(st.get_cell(3, 2) == bos::sheets::CellValue(std::string("2026-12-31")));
    CHECK(st.get_cell(4, 2) == bos::sheets::CellValue(std::string("2026-12-31 12:00:00")));
    CHECK(d.number_formats()["0:5:2"].kind == bos::sheets::NumberStyleKind::Percentage);
    CHECK(st.get_cell(6, 2) == bos::sheets::CellValue(std::string("TRUE")));
    CHECK_EQ(d.formulas()["0:0:5"], "=B6*2");
    CHECK(st.get_cell(0, 0) == bos::sheets::CellValue{});
}

TEST(csv) {
    using bos::sheets::CsvCodec;
    const auto grid = CsvCodec::parse_grid("a,\"b \"\"q\"\"\nline\",007\r\n1.5,,12345678901234567890\n");
    CHECK_EQ(grid.size(), size_t{2});
    CHECK_EQ(grid[0][1], "b \"q\"\nline");
    bos::sheets::ColumnStore s;
    CsvCodec::load_grid(s, grid);
    CHECK(s.get_cell(2, 0) == bos::sheets::CellValue(std::string("007")));
    CHECK(s.get_cell(0, 1) == bos::sheets::CellValue(1.5));
    CHECK(s.get_cell(2, 1) == bos::sheets::CellValue(std::string("12345678901234567890")));
    s.set_number(70, 2000, 1.0 / 3.0);
    bos::sheets::ColumnStore again;
    CsvCodec::load_grid(again, CsvCodec::parse_grid(CsvCodec::serialize_sheet(s)));
    CHECK(again.get_cell(70, 2000) == s.get_cell(70, 2000));
    CHECK(again.get_cell(1, 0) == s.get_cell(1, 0));
}

TEST(pdf_paginates_and_is_well_formed) {
    std::string text = "# Report (draft) \\ 1\n\n";
    for (int i = 0; i < 120; ++i) text += "Paragraph " + std::to_string(i) + " with enough words in it that the line has to be wrapped at the right margin of the page, twice or so.\n";
    text += "\n| A | B |\n| --- | --- |\n| cell | \xE2\x82\xAC 5 |\n---\nlast";
    const auto f = temp_file("a.pdf");
    CHECK(bos::formats::PDFExporter::export_word("T", text, f));
    const std::string pdf = read_text(f);
    CHECK(pdf.starts_with("%PDF-1.4") && pdf.ends_with("%%EOF\n"));
    CHECK(pdf.find("\\2005") != std::string::npos || pdf.find("\\200 5") != std::string::npos); // The euro sign in WinAnsi
    std::smatch m;
    CHECK(std::regex_search(pdf, m, std::regex("/Count (\\d+)")));
    CHECK(std::stoi(m[1]) >= 6);
    // Every cross-reference entry points at its object
    const size_t xref = std::stoul(pdf.substr(pdf.rfind("startxref") + 10));
    CHECK_EQ(pdf.substr(xref, 4), "xref");
    std::istringstream table(pdf.substr(xref));
    std::string line;
    std::getline(table, line); std::getline(table, line); std::getline(table, line);
    for (int id = 1; std::getline(table, line) && !line.starts_with("trailer"); ++id) CHECK(pdf.substr(std::stoul(line.substr(0, 10))).starts_with(std::to_string(id) + " 0 obj"));
}

TEST(mermaid_and_charts) {
    const auto s = bos::slides::MermaidLayoutEngine::layout_flowchart("graph LR\nA[Start] --> B{Check it}\nB -->|yes| C((Done)) --> D\nB -->|no| A");
    CHECK_EQ(s.nodes.size(), size_t{4});
    CHECK_EQ(s.edges.size(), size_t{4});
    CHECK_EQ(s.nodes[1].label, "Check it");
    CHECK_EQ(s.edges[1].label, "yes");
    CHECK(s.nodes[3].position.x > s.nodes[2].position.x && s.nodes[2].position.x > s.nodes[1].position.x);
    const auto c = bos::slides::SlideScene::parse_chart("CHART|PIE|Costs: 2026|a:1,b c:-2.5");
    CHECK(c && c->kind == "PIE" && c->points.size() == 2 && c->points[1].second == -2.5 && c->title == "Costs: 2026");
}

TEST(xml_scanner_survives_garbage) {
    for (const std::string xml : {"<a", "<a b='", "&#x110000;&;&bogus;", "<a/><!--", "</>", "<a b=\"1>2\">t</a>", ""}) {
        bos::formats::XmlScanner x(xml);
        int n = 0;
        while (x.next() != bos::formats::XmlScanner::Event::End && n < 100) ++n;
        CHECK(n < 100);
    }
}
