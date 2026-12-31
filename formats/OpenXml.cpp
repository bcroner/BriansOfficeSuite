#include "OpenXml.hpp"
#include "FormulaEngine.hpp"
#include "MarkdownBlocks.hpp"
#include "XmlScanner.hpp"
#include "ZipArchiveReader.hpp"
#include "ZipArchiveWriter.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace bos::formats {

using bos::sheets::CellValue;
using bos::sheets::FormulaEngine;
using bos::sheets::FormulaKey;
using bos::sheets::NumberStyleKind;
using Event = XmlScanner::Event;

namespace {

const std::string kXml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
const std::string kRelNs = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
const std::string kPkgRelNs = "http://schemas.openxmlformats.org/package/2006/relationships";
const std::string kTypesNs = "http://schemas.openxmlformats.org/package/2006/content-types";
const std::string kWordNs = "http://schemas.openxmlformats.org/wordprocessingml/2006/main";
const std::string kSheetNs = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";

std::string relationship(const std::string& id, const std::string& type, const std::string& target) {
    return "<Relationship Id=\"" + id + "\" Type=\"" + kRelNs + "/" + type + "\" Target=\"" + target + "\"/>";
}

std::string number_text(double v) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.17g", v);
    return buf;
}

// ---------------------------------------------------------------- .docx

std::string word_run(const TextRun& r) {
    std::string props;
    if (r.code) props += "<w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\" w:cs=\"Courier New\"/>";
    if (r.bold) props += "<w:b/>";
    if (r.italic) props += "<w:i/>";
    std::string out = "<w:r>";
    if (!props.empty()) out += "<w:rPr>" + props + "</w:rPr>";
    std::string_view rest = r.text;
    while (true) { // Tabs are elements of their own
        const size_t tab = rest.find('\t');
        const std::string_view part = rest.substr(0, tab);
        if (!part.empty()) out += "<w:t xml:space=\"preserve\">" + XmlScanner::escape(part) + "</w:t>";
        if (tab == std::string_view::npos) break;
        out += "<w:tab/>";
        rest.remove_prefix(tab + 1);
    }
    return out + "</w:r>";
}

std::string word_paragraph(const std::string& props, const std::string& text, bool bold = false) {
    std::string out = "<w:p>";
    if (!props.empty()) out += "<w:pPr>" + props + "</w:pPr>";
    for (auto run : MarkdownBlocks::runs(text)) {
        run.bold = run.bold || bold;
        out += word_run(run);
    }
    return out + "</w:p>";
}

std::string word_styles() {
    std::string s = kXml + "<w:styles xmlns:w=\"" + kWordNs + "\"><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:cs=\"Calibri\"/><w:sz w:val=\"22\"/></w:rPr></w:rPrDefault>"
                    "<w:pPrDefault><w:pPr><w:spacing w:after=\"120\"/></w:pPr></w:pPrDefault></w:docDefaults>"
                    "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/></w:style>";
    static constexpr int kSizes[] = {36, 30, 26, 24, 22, 22};
    for (int i = 1; i <= 6; ++i) {
        const std::string n = std::to_string(i);
        s += "<w:style w:type=\"paragraph\" w:styleId=\"Heading" + n + "\"><w:name w:val=\"heading " + n + "\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/>"
             "<w:pPr><w:keepNext/><w:spacing w:before=\"240\" w:after=\"80\"/><w:outlineLvl w:val=\"" + std::to_string(i - 1) + "\"/></w:pPr>"
             "<w:rPr><w:b/><w:sz w:val=\"" + std::to_string(kSizes[i - 1]) + "\"/></w:rPr></w:style>";
    }
    s += "<w:style w:type=\"paragraph\" w:styleId=\"Quote\"><w:name w:val=\"Quote\"/><w:basedOn w:val=\"Normal\"/><w:pPr><w:ind w:left=\"720\"/></w:pPr><w:rPr><w:i/></w:rPr></w:style>";
    s += "<w:style w:type=\"paragraph\" w:styleId=\"Code\"><w:name w:val=\"Code\"/><w:basedOn w:val=\"Normal\"/><w:pPr><w:spacing w:after=\"0\"/></w:pPr><w:rPr><w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\" w:cs=\"Courier New\"/><w:sz w:val=\"20\"/></w:rPr></w:style>";
    return s + "</w:styles>";
}

// numId 1 is the bullet list; every ordered list has its own number so that it starts again
std::string word_numbering(const std::vector<int>& ordered_starts) {
    std::string s = kXml + "<w:numbering xmlns:w=\"" + kWordNs + "\">";
    for (int kind = 0; kind < 2; ++kind) {
        s += "<w:abstractNum w:abstractNumId=\"" + std::to_string(kind) + "\"><w:multiLevelType w:val=\"hybridMultilevel\"/>";
        for (int l = 0; l < 6; ++l) {
            s += "<w:lvl w:ilvl=\"" + std::to_string(l) + "\"><w:start w:val=\"1\"/><w:numFmt w:val=\"" + (kind == 0 ? "bullet" : "decimal") + "\"/><w:lvlText w:val=\"" +
                 (kind == 0 ? std::string("\xE2\x80\xA2") : "%" + std::to_string(l + 1) + ".") + "\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"" + std::to_string(720 * (l + 1)) + "\" w:hanging=\"360\"/></w:pPr></w:lvl>";
        }
        s += "</w:abstractNum>";
    }
    s += "<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>";
    for (size_t i = 0; i < ordered_starts.size(); ++i) {
        s += "<w:num w:numId=\"" + std::to_string(i + 2) + "\"><w:abstractNumId w:val=\"1\"/><w:lvlOverride w:ilvl=\"0\"><w:startOverride w:val=\"" + std::to_string(ordered_starts[i]) + "\"/></w:lvlOverride></w:num>";
    }
    return s + "</w:numbering>";
}

std::string word_table(const bos::word::MarkdownTable& t) {
    const size_t cols = std::max<size_t>(1, t.headers.size());
    std::string s = "<w:tbl><w:tblPr><w:tblW w:w=\"5000\" w:type=\"pct\"/><w:tblBorders>";
    for (const char* side : {"top", "left", "bottom", "right", "insideH", "insideV"}) s += std::string("<w:") + side + " w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"808080\"/>";
    s += "</w:tblBorders></w:tblPr><w:tblGrid>";
    for (size_t c = 0; c < cols; ++c) s += "<w:gridCol w:w=\"" + std::to_string(9360 / cols) + "\"/>";
    s += "</w:tblGrid>";
    const auto row = [&](const std::vector<std::string>& cells, bool head) {
        s += "<w:tr>";
        if (head) s += "<w:trPr><w:tblHeader/></w:trPr>";
        for (size_t c = 0; c < cols; ++c) s += "<w:tc><w:tcPr><w:tcW w:w=\"" + std::to_string(9360 / cols) + "\" w:type=\"dxa\"/></w:tcPr>" + word_paragraph("<w:spacing w:after=\"0\"/>", c < cells.size() ? cells[c] : "", head) + "</w:tc>";
        s += "</w:tr>";
    };
    row(t.headers, true);
    for (const auto& r : t.rows) row(r, false);
    return s + "</w:tbl>";
}

std::string markdown_wrap(const std::string& text, bool bold, bool italic) {
    const size_t a = text.find_first_not_of(' '), b = text.find_last_not_of(' ');
    if (a == std::string::npos || (!bold && !italic)) return text;
    const std::string mark = std::string(bold ? "**" : "") + (italic ? "*" : "");
    return text.substr(0, a) + mark + text.substr(a, b - a + 1) + (italic ? "*" : "") + (bold ? "**" : "") + text.substr(b + 1);
}

// ---------------------------------------------------------------- .xlsx

// Functions newer than Excel 2007 carry a prefix inside the file
const char* const kPrefixed[] = {"CONCAT", "TEXTJOIN", "XLOOKUP", "IFS", "SWITCH", "MAXIFS", "MINIFS", "IFNA", "XOR", "STDEV.S", "STDEV.P", "VAR.S", "VAR.P", "RANK.EQ", "PERCENTILE.INC",
                                 "QUARTILE.INC", "MODE.SNGL", "CEILING.MATH", "FLOOR.MATH", "BITAND", "BITOR", "BITXOR", "BITLSHIFT", "BITRSHIFT", "DAYS", "BASE", "DECIMAL", "ARABIC"};

std::string to_excel_formula(std::string_view f) {
    std::string out;
    bool text = false, sheet = false;
    for (size_t i = 1; i < f.size();) {
        if (f[i] == '"' && !sheet) text = !text;
        else if (f[i] == '\'' && !text) sheet = !sheet;
        if (!text && !sheet && std::isalpha(static_cast<unsigned char>(f[i])) != 0) {
            size_t j = i;
            while (j < f.size() && (std::isalnum(static_cast<unsigned char>(f[j])) != 0 || f[j] == '.' || f[j] == '_')) ++j;
            std::string word(f.substr(i, j - i));
            std::string up = word;
            for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (j < f.size() && f[j] == '(') {
                if (std::find(std::begin(kPrefixed), std::end(kPrefixed), up) != std::end(kPrefixed)) up = "_xlfn." + up;
                word = up;
            }
            out += word;
            i = j;
            continue;
        }
        out.push_back(f[i++]);
    }
    return out;
}

std::string from_excel_formula(std::string f) {
    for (const char* prefix : {"_xlfn._xlws.", "_xlfn.", "_xlws."}) {
        const std::string p = prefix;
        for (size_t at = f.find(p); at != std::string::npos; at = f.find(p, at)) f.erase(at, p.size());
    }
    return "=" + f;
}

bool exportable(std::string_view formula) {
    std::string up;
    for (char c : formula) up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    return up.find("SQL(") == std::string::npos && up.find("LINEST(") == std::string::npos && FormulaEngine::parse(formula) != nullptr;
}

std::string excel_format_code(const bos::sheets::CellNumberFormat& f) {
    const std::string places = f.decimal_places == 0 ? "" : "." + std::string(f.decimal_places, '0');
    switch (f.kind) {
        case NumberStyleKind::Currency: return std::string("\"") + (static_cast<unsigned char>(f.currency_symbol) < 0x80 ? f.currency_symbol : '$') + "\"#,##0" + places;
        case NumberStyleKind::Percentage: return "0" + places + "%";
        case NumberStyleKind::Scientific: return "0" + places + "E+00";
        case NumberStyleKind::Fixed: return "#,##0" + places;
        case NumberStyleKind::General: break;
    }
    return "General";
}

struct ImportedStyle {
    bool date{false};
    bos::sheets::CellNumberFormat format;
};

ImportedStyle classify_format(int id, const std::string& code) {
    ImportedStyle out;
    if ((id >= 14 && id <= 22) || (id >= 45 && id <= 47)) { out.date = true; return out; }
    std::string c = code;
    if (id == 9) c = "0%";
    else if (id == 10) c = "0.00%";
    else if (id == 11) c = "0.00E+00";
    else if (id == 2) c = "0.00";
    else if (id == 3) c = "#,##0";
    else if (id == 4) c = "#,##0.00";
    else if (id >= 5 && id <= 8) c = id < 7 ? "$#,##0" : "$#,##0.00";
    c = c.substr(0, c.find(';'));
    std::string bare; // Without quoted text, [colour] parts and escapes
    bool quoted = false;
    int bracket = 0;
    bool dollar = false;
    for (size_t i = 0; i < c.size(); ++i) {
        if (c[i] == '$') dollar = true;
        if (c[i] == '"') { quoted = !quoted; continue; }
        if (quoted) continue;
        if (c[i] == '[') ++bracket;
        else if (c[i] == ']') { if (bracket > 0) --bracket; continue; }
        else if (c[i] == '\\') { ++i; continue; }
        if (bracket == 0) bare.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c[i]))));
    }
    if (bare.empty() || bare == "general" || bare == "@") return out;
    if (bare.find_first_of("ymdhs") != std::string::npos && bare.find('e') == std::string::npos && bare.find('0') == std::string::npos) { out.date = true; return out; }
    const size_t dot = bare.find('.');
    size_t places = 0;
    if (dot != std::string::npos) while (dot + 1 + places < bare.size() && (bare[dot + 1 + places] == '0' || bare[dot + 1 + places] == '#')) ++places;
    out.format.decimal_places = static_cast<uint8_t>(std::min<size_t>(places, 6));
    if (bare.find('%') != std::string::npos) out.format.kind = NumberStyleKind::Percentage;
    else if (bare.find("e+") != std::string::npos) out.format.kind = NumberStyleKind::Scientific;
    else if (dollar) out.format.kind = NumberStyleKind::Currency;
    else if (dot != std::string::npos || bare.find(',') != std::string::npos) out.format.kind = NumberStyleKind::Fixed;
    return out;
}

std::vector<ImportedStyle> read_styles(const std::string& xml) {
    std::map<int, std::string> codes;
    std::vector<ImportedStyle> out;
    XmlScanner x(xml);
    bool in_xfs = false;
    while (x.next() != Event::End) {
        if (x.opened("numFmt")) codes[std::atoi(x.attr("numFmtId").c_str())] = x.attr("formatCode");
        else if (x.opened("cellXfs")) in_xfs = true;
        else if (x.closed("cellXfs")) in_xfs = false;
        else if (in_xfs && x.opened("xf")) {
            const int id = std::atoi(x.attr("numFmtId").c_str());
            out.push_back(classify_format(id, codes.contains(id) ? codes[id] : ""));
        }
    }
    return out;
}

std::vector<std::string> read_shared_strings(const std::string& xml) {
    std::vector<std::string> out;
    XmlScanner x(xml);
    bool in_text = false;
    int phonetic = 0;
    while (x.next() != Event::End) {
        if (x.opened("si")) out.emplace_back();
        else if (x.opened("rPh")) ++phonetic;
        else if (x.closed("rPh")) --phonetic;
        else if (x.opened("t")) in_text = true;
        else if (x.closed("t")) in_text = false;
        else if (in_text && phonetic == 0 && !out.empty()) out.back() += x.text();
        if (x.closed("t")) in_text = false;
    }
    return out;
}

std::optional<std::pair<uint32_t, size_t>> parse_cell_name(const std::string& ref) {
    const auto node = FormulaEngine::parse("=" + ref);
    if (!node || node->type != bos::sheets::FormulaNode::Type::Range || !node->range.single) return std::nullopt;
    return std::make_pair(node->range.c0, node->range.r0);
}

std::map<std::string, std::string> read_relationships(const std::string& xml) {
    std::map<std::string, std::string> out;
    XmlScanner x(xml);
    while (x.next() != Event::End) if (x.opened("Relationship")) out[x.attr("Id")] = x.attr("Target");
    return out;
}

void read_worksheet(const std::string& xml, size_t sheet, bos::sheets::WorkbookDocument& wb, const std::vector<std::string>& strings, const std::vector<ImportedStyle>& styles, bool date1904) {
    auto& store = wb.workbook().sheet_at(sheet).store;
    struct Shared { std::string formula; uint32_t col; size_t row; };
    std::map<std::string, Shared> shared;
    XmlScanner x(xml);
    size_t row = 0, next_row = 0;
    uint32_t col = 0, next_col = 0;
    std::string type, value, formula, formula_type, shared_id;
    size_t style = 0;
    bool in_cell = false, has_formula = false;
    enum class Part : uint8_t { None, Value, Formula } part = Part::None;
    while (x.next() != Event::End) {
        if (x.opened("row")) {
            const std::string r = x.attr("r");
            row = r.empty() ? next_row : std::strtoull(r.c_str(), nullptr, 10) - 1;
            next_row = row + 1;
            next_col = 0;
        } else if (x.opened("c")) {
            in_cell = true;
            has_formula = false;
            col = next_col;
            if (const auto at = parse_cell_name(x.attr("r"))) { col = at->first; row = at->second; }
            next_col = col + 1;
            type = x.attr("t");
            style = static_cast<size_t>(std::strtoul(x.attr("s").c_str(), nullptr, 10));
            value.clear();
            formula.clear();
        } else if (in_cell && (x.opened("v") || x.opened("t"))) part = Part::Value;
        else if (in_cell && x.opened("f")) { part = Part::Formula; has_formula = true; formula_type = x.attr("t"); shared_id = x.attr("si"); }
        else if (x.closed("v") || x.closed("t") || x.closed("f")) part = Part::None;
        else if (x.closed("c")) {
            in_cell = false;
            const ImportedStyle st = style < styles.size() ? styles[style] : ImportedStyle{};
            const std::string key = FormulaKey{sheet, col, row}.str();
            if (type == "s") {
                const size_t i = std::strtoull(value.c_str(), nullptr, 10);
                if (!value.empty() && i < strings.size()) store.set_string(col, row, strings[i]);
            } else if (type == "b") store.set_string(col, row, value == "1" ? "TRUE" : "FALSE");
            else if (type == "str" || type == "inlineStr" || type == "e" || type == "d") { if (!value.empty()) store.set_string(col, row, value); }
            else if (!value.empty()) {
                const double v = std::strtod(value.c_str(), nullptr);
                if (st.date) store.set_string(col, row, FormulaEngine::format_date(v + (date1904 ? 1462.0 : 0.0)));
                else {
                    store.set_number(col, row, v);
                    if (st.format.kind != NumberStyleKind::General) wb.number_formats()[key] = st.format;
                }
            }
            if (has_formula) {
                if (formula_type == "shared") {
                    if (!formula.empty()) shared[shared_id] = {formula, col, row};
                    else if (const auto it = shared.find(shared_id); it != shared.end()) {
                        formula = FormulaEngine::shift_references(it->second.formula, static_cast<int64_t>(col) - it->second.col, static_cast<int64_t>(row) - static_cast<int64_t>(it->second.row));
                    }
                }
                // A formula this suite cannot read keeps the value Excel computed
                const std::string text = from_excel_formula(formula);
                if (!formula.empty() && formula_type != "dataTable" && FormulaEngine::parse(text)) wb.formulas()[key] = text;
            }
        } else if (x.name().empty() || part != Part::None) {
            if (part == Part::Value) value += x.text();
            else if (part == Part::Formula) formula += x.text();
        }
    }
}

} // namespace

bool OpenXml::export_docx(const bos::word::WordDocument& doc, const std::filesystem::path& path) {
    std::string body;
    std::vector<int> ordered;
    bool in_ordered = false;
    const auto blocks = MarkdownBlocks::parse(doc.buffer().str());
    for (const auto& b : blocks) {
        const bool list = b.kind == TextBlock::Kind::Ordered;
        if (list && !in_ordered) ordered.push_back(b.number);
        in_ordered = list || (in_ordered && b.kind == TextBlock::Kind::Bullet && b.level > 0);
        switch (b.kind) {
            case TextBlock::Kind::Heading: body += word_paragraph("<w:pStyle w:val=\"Heading" + std::to_string(b.level) + "\"/>", b.text); break;
            case TextBlock::Kind::Bullet:
            case TextBlock::Kind::Ordered:
                body += word_paragraph("<w:numPr><w:ilvl w:val=\"" + std::to_string(b.level) + "\"/><w:numId w:val=\"" + std::to_string(list ? ordered.size() + 1 : 1) + "\"/></w:numPr>", b.text);
                break;
            case TextBlock::Kind::Quote: body += word_paragraph("<w:pStyle w:val=\"Quote\"/>", b.text); break;
            case TextBlock::Kind::Code: body += "<w:p><w:pPr><w:pStyle w:val=\"Code\"/></w:pPr>" + word_run({b.text, false, false, false}) + "</w:p>"; break;
            case TextBlock::Kind::Table: body += word_table(b.table); break;
            case TextBlock::Kind::PageBreak: body += "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>"; break;
            case TextBlock::Kind::Paragraph: body += word_paragraph("", b.text); break;
        }
    }
    if (!blocks.empty() && blocks.back().kind == TextBlock::Kind::Table) body += "<w:p/>"; // Word requires a paragraph after a table

    bos::core::ZipArchiveWriter zip;
    zip.add_file("[Content_Types].xml", kXml + "<Types xmlns=\"" + kTypesNs + "\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/></Types>");
    zip.add_file("_rels/.rels", kXml + "<Relationships xmlns=\"" + kPkgRelNs + "\">" + relationship("rId1", "officeDocument", "word/document.xml") + "</Relationships>");
    zip.add_file("word/_rels/document.xml.rels", kXml + "<Relationships xmlns=\"" + kPkgRelNs + "\">" + relationship("rId1", "styles", "styles.xml") + relationship("rId2", "numbering", "numbering.xml") + "</Relationships>");
    zip.add_file("word/styles.xml", word_styles());
    zip.add_file("word/numbering.xml", word_numbering(ordered));
    zip.add_file("word/document.xml", kXml + "<w:document xmlns:w=\"" + kWordNs + "\"><w:body>" + body +
        "<w:sectPr><w:pgSz w:w=\"12240\" w:h=\"15840\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" w:header=\"720\" w:footer=\"720\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
    return zip.write_to_file(path);
}

bool OpenXml::import_docx(const std::filesystem::path& path, bos::word::WordDocument& doc) {
    bos::core::ZipArchiveReader zip;
    if (!zip.open(path) || !zip.has_entry("word/document.xml")) return false;
    const std::string xml = zip.extract_string("word/document.xml");
    if (xml.empty()) return false;

    // Which list numbers are ordered, and which style ids are headings
    std::map<std::string, bool> abstract_ordered, num_ordered;
    if (const std::string numbering = zip.extract_string("word/numbering.xml"); !numbering.empty()) {
        XmlScanner x(numbering);
        std::string abstract_id, num_id;
        while (x.next() != Event::End) {
            if (x.opened("abstractNum")) abstract_id = x.attr("abstractNumId");
            else if (x.opened("numFmt") && !abstract_ordered.contains(abstract_id)) abstract_ordered[abstract_id] = x.attr("val") != "bullet" && x.attr("val") != "none";
            else if (x.opened("num")) num_id = x.attr("numId");
            else if (x.opened("abstractNumId")) num_ordered[num_id] = abstract_ordered[x.attr("val")];
        }
    }
    std::map<std::string, int> heading;
    if (const std::string styles = zip.extract_string("word/styles.xml"); !styles.empty()) {
        XmlScanner x(styles);
        std::string id;
        while (x.next() != Event::End) {
            if (x.opened("style")) id = x.attr("styleId");
            else if (x.opened("name")) {
                const std::string n = x.attr("val");
                if (n.size() == 9 && (n.starts_with("heading ") || n.starts_with("Heading ")) && n[8] >= '1' && n[8] <= '6') heading[id] = n[8] - '0';
                else if (n == "Title") heading[id] = 1;
            }
        }
    }

    struct Table { std::vector<std::vector<std::string>> rows; };
    std::vector<Table> tables;
    std::string out, para, run, style, num, cell;
    int level = 0, deleted = 0;
    bool bold = false, italic = false, in_run_props = false, in_text = false, in_code = false;
    std::map<std::string, int> counters;
    const auto flag = [](const XmlScanner& x) { const std::string v = x.attr("val"); return v != "0" && v != "false"; };
    const auto close_code = [&] { if (in_code) { out += "```\n"; in_code = false; } };

    XmlScanner x(xml);
    while (x.next() != Event::End) {
        if (x.opened("tbl")) { close_code(); tables.emplace_back(); }
        else if (x.closed("tbl") && !tables.empty()) {
            Table t = std::move(tables.back());
            tables.pop_back();
            if (!t.rows.empty()) { // The first row is a header in Markdown and needs no bold marks
                for (auto& c : t.rows[0]) if (c.size() > 4 && c.starts_with("**") && c.find("**", 2) == c.size() - 2) c = c.substr(2, c.size() - 4);
            }
            size_t cols = 0;
            for (const auto& r : t.rows) cols = std::max(cols, r.size());
            std::string md;
            for (size_t r = 0; r < t.rows.size(); ++r) {
                md += "|";
                for (size_t c = 0; c < cols; ++c) md += " " + (c < t.rows[r].size() ? t.rows[r][c] : "") + " |";
                md += "\n";
                if (r == 0) { md += "|"; for (size_t c = 0; c < cols; ++c) md += " --- |"; md += "\n"; }
            }
            if (tables.empty()) out += md;
            else for (const auto& r : t.rows) for (const auto& c : r) cell += (cell.empty() ? "" : " ") + c; // A nested table is flattened into its cell
        }
        else if (x.opened("tr") && !tables.empty()) tables.back().rows.emplace_back();
        else if (x.opened("tc")) cell.clear();
        else if (x.closed("tc") && !tables.empty() && !tables.back().rows.empty()) { tables.back().rows.back().push_back(cell); cell.clear(); }
        else if (x.opened("p")) { para.clear(); style.clear(); num.clear(); level = 0; }
        else if (x.opened("pStyle")) style = x.attr("val");
        else if (x.opened("numId")) num = x.attr("val");
        else if (x.opened("ilvl")) level = std::atoi(x.attr("val").c_str());
        else if (x.opened("del") || x.opened("moveFrom")) ++deleted; // Tracked deletions
        else if (x.closed("del") || x.closed("moveFrom")) --deleted;
        else if (x.opened("r")) { run.clear(); bold = italic = false; }
        else if (x.opened("rPr")) in_run_props = true;
        else if (x.closed("rPr")) in_run_props = false;
        else if (in_run_props && x.opened("b")) bold = flag(x);
        else if (in_run_props && x.opened("i")) italic = flag(x);
        else if (x.opened("t")) in_text = true;
        else if (x.closed("t")) in_text = false;
        else if (x.opened("tab") && !in_run_props && x.attr("pos").empty()) run += "\t";
        else if (x.opened("br") || x.opened("cr")) run += x.attr("type") == "page" ? "\n---\n" : "\n";
        else if (x.opened("noBreakHyphen")) run += "-";
        else if (x.closed("r")) { if (deleted <= 0) para += heading.contains(style) || style == "Code" ? run : markdown_wrap(run, bold, italic); run.clear(); }
        else if (x.closed("p")) {
            for (const char* seam : {"****", "******"}) { // Neighbouring bold runs join up
                for (size_t at = para.find(seam); at != std::string::npos; at = para.find(seam)) para.erase(at, std::char_traits<char>::length(seam));
            }
            if (!tables.empty()) {
                std::replace(para.begin(), para.end(), '\n', ' ');
                std::string safe;
                for (char c : para) { if (c == '|') safe += "/"; else safe.push_back(c); }
                cell += (cell.empty() || safe.empty() ? "" : " ") + safe;
                continue;
            }
            if (style == "Code") {
                if (!in_code) { out += "```\n"; in_code = true; }
                out += para + "\n";
                continue;
            }
            close_code();
            if (para == "\n---\n") { out += "---\n"; continue; }
            if (const auto h = heading.find(style); h != heading.end() && !para.empty()) out += std::string(static_cast<size_t>(h->second), '#') + " ";
            else if (style == "Quote") out += "> ";
            else if (!num.empty() && num != "0") {
                out += std::string(static_cast<size_t>(std::clamp(level, 0, 5)) * 2, ' ');
                out += num_ordered[num] ? std::to_string(++counters[num + ":" + std::to_string(level)]) + ". " : "- ";
            }
            out += para + "\n";
        }
        else if (in_text) run += x.text();
    }
    close_code();
    if (!out.empty() && out.back() == '\n') out.pop_back();
    doc.buffer() = bos::word::PieceTable(std::move(out));
    doc.history().clear();
    return true;
}

bool OpenXml::export_xlsx(const bos::sheets::WorkbookDocument& wb, const std::filesystem::path& path) {
    const auto& sheets = wb.workbook().sheets();
    std::map<std::string, size_t> style_ids; // Format code -> cellXfs index
    const auto style_of = [&](const std::string& key) -> size_t {
        const auto f = wb.number_formats().find(key);
        if (f == wb.number_formats().end() || f->second.kind == NumberStyleKind::General) return 0;
        return style_ids.emplace(excel_format_code(f->second), style_ids.size() + 1).first->second;
    };

    bos::core::ZipArchiveWriter zip;
    std::string types, rels, tabs;
    for (size_t s = 0; s < sheets.size(); ++s) {
        const std::string n = std::to_string(s + 1);
        types += "<Override PartName=\"/xl/worksheets/sheet" + n + ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
        rels += relationship("rId" + n, "worksheet", "worksheets/sheet" + n + ".xml");
        std::string name = sheets[s].name; // Excel: at most 31 characters, none of []:*?/\, unique
        for (char& c : name) if (std::string_view("[]:*?/\\").find(c) != std::string_view::npos) c = '_';
        if (name.size() > 31) { size_t cut = 31; while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0U) == 0x80U) --cut; name.resize(cut); }
        if (name.empty()) name = "Sheet" + n;
        tabs += "<sheet name=\"" + XmlScanner::escape(name) + "\" sheetId=\"" + n + "\" r:id=\"rId" + n + "\"/>";

        std::map<size_t, std::map<uint32_t, CellValue>> rows;
        sheets[s].store.for_each_cell([&](uint32_t c, size_t r, const CellValue& v) { rows[r][c] = v; });
        std::string xml = kXml + "<worksheet xmlns=\"" + kSheetNs + "\"><sheetData>";
        for (const auto& [r, cells] : rows) {
            xml += "<row r=\"" + std::to_string(r + 1) + "\">";
            for (const auto& [c, v] : cells) {
                const std::string key = FormulaKey{s, c, r}.str();
                const auto f = wb.formulas().find(key);
                const std::string formula = f != wb.formulas().end() && exportable(f->second) ? "<f>" + XmlScanner::escape(to_excel_formula(f->second)) + "</f>" : "";
                xml += "<c r=\"" + FormulaEngine::cell_name(c, r) + "\"";
                if (const size_t st = style_of(key); st != 0) xml += " s=\"" + std::to_string(st) + "\"";
                if (std::holds_alternative<double>(v)) {
                    xml += ">" + formula + "<v>" + number_text(std::get<double>(v)) + "</v></c>";
                    continue;
                }
                const std::string& t = std::get<std::string>(v);
                const auto value = bos::sheets::FormulaValue::from_cell(v);
                if (value.kind == bos::sheets::FormulaValue::Kind::Bool) xml += " t=\"b\">" + formula + "<v>" + (value.num != 0.0 ? "1" : "0") + "</v></c>";
                else if (!formula.empty()) xml += " t=\"str\">" + formula + "<v>" + XmlScanner::escape(t) + "</v></c>";
                else xml += " t=\"inlineStr\"><is><t xml:space=\"preserve\">" + XmlScanner::escape(t) + "</t></is></c>";
            }
            xml += "</row>";
        }
        zip.add_file("xl/worksheets/sheet" + n + ".xml", xml + "</sheetData></worksheet>");
    }

    std::vector<std::string> codes(style_ids.size());
    for (const auto& [code, id] : style_ids) codes[id - 1] = code;
    std::string fmts, xfs = "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>";
    for (size_t i = 0; i < codes.size(); ++i) {
        const std::string id = std::to_string(164 + i);
        fmts += "<numFmt numFmtId=\"" + id + "\" formatCode=\"" + XmlScanner::escape(codes[i]) + "\"/>";
        xfs += "<xf numFmtId=\"" + id + "\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>";
    }
    zip.add_file("xl/styles.xml", kXml + "<styleSheet xmlns=\"" + kSheetNs + "\">" + (fmts.empty() ? "" : "<numFmts count=\"" + std::to_string(codes.size()) + "\">" + fmts + "</numFmts>") +
        "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts><fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders><cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"" + std::to_string(codes.size() + 1) + "\">" + xfs + "</cellXfs></styleSheet>");
    zip.add_file("[Content_Types].xml", kXml + "<Types xmlns=\"" + kTypesNs + "\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>" + types + "</Types>");
    zip.add_file("_rels/.rels", kXml + "<Relationships xmlns=\"" + kPkgRelNs + "\">" + relationship("rId1", "officeDocument", "xl/workbook.xml") + "</Relationships>");
    zip.add_file("xl/_rels/workbook.xml.rels", kXml + "<Relationships xmlns=\"" + kPkgRelNs + "\">" + rels + relationship("rId" + std::to_string(sheets.size() + 1), "styles", "styles.xml") + "</Relationships>");
    zip.add_file("xl/workbook.xml", kXml + "<workbook xmlns=\"" + kSheetNs + "\" xmlns:r=\"" + kRelNs + "\"><bookViews><workbookView activeTab=\"" + std::to_string(wb.workbook().active_index()) + "\"/></bookViews><sheets>" + tabs +
        "</sheets><calcPr fullCalcOnLoad=\"1\"/></workbook>");
    return zip.write_to_file(path);
}

bool OpenXml::import_xlsx(const std::filesystem::path& path, bos::sheets::WorkbookDocument& wb) {
    bos::core::ZipArchiveReader zip;
    if (!zip.open(path) || !zip.has_entry("xl/workbook.xml")) return false;
    const auto rels = read_relationships(zip.extract_string("xl/_rels/workbook.xml.rels"));
    const auto strings = read_shared_strings(zip.extract_string("xl/sharedStrings.xml"));
    const auto styles = read_styles(zip.extract_string("xl/styles.xml"));

    std::vector<std::pair<std::string, std::string>> tabs; // Name, part
    bool date1904 = false;
    const std::string workbook = zip.extract_string("xl/workbook.xml");
    XmlScanner x(workbook);
    while (x.next() != Event::End) {
        if (x.opened("workbookPr")) date1904 = x.attr("date1904") == "1" || x.attr("date1904") == "true";
        if (!x.opened("sheet")) continue;
        const auto rel = rels.find(x.attr("id"));
        if (rel == rels.end()) continue;
        tabs.emplace_back(x.attr("name"), rel->second.starts_with("/") ? rel->second.substr(1) : "xl/" + rel->second);
    }

    bos::sheets::WorkbookDocument loaded;
    size_t count = 0;
    for (const auto& [name, part] : tabs) {
        const std::string xml = zip.extract_string(part);
        if (xml.find("worksheet") == std::string::npos) continue; // Chart sheets have no cells
        if (count == 0) loaded.workbook().sheet_at(0).name = name;
        else (void)loaded.workbook().add_sheet(name);
        read_worksheet(xml, count++, loaded, strings, styles, date1904);
    }
    if (count == 0) return false;
    (void)loaded.workbook().select_sheet(0);
    loaded.metadata() = wb.metadata();
    wb.workbook() = std::move(loaded.workbook());
    wb.formulas() = std::move(loaded.formulas());
    wb.number_formats() = std::move(loaded.number_formats());
    return true;
}

} // namespace bos::formats
