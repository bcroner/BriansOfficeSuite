#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "IGDCCodecBridge.hpp"
#include "CsvCodec.hpp"
#include "FormulaEngine.hpp"
#include "HtmlExporter.hpp"
#include "MailEngine.hpp"
#include "OpenXml.hpp"
#include "PDFExporter.hpp"
#include "SlideHtmlExporter.hpp"
#include "SlideProperties.hpp"
#include "Version.hpp"
#include "WordEngine.hpp"
#include "WorkbookDocument.hpp"

namespace fs = std::filesystem;

namespace {

std::string to_lower(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string read_entire_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Splits a standard RFC 4155 .mbox archive into individual RFC 5322 messages
size_t ingest_mbox_file(const fs::path& mbox_path, bos::mail::MailStoreDocument& store) {
    std::ifstream in(mbox_path);
    if (!in) return 0;

    std::string line;
    std::string current_msg;
    size_t count = 0;

    auto flush_msg = [&]() {
        if (!current_msg.empty()) {
            store.ingest_raw_mime(current_msg);
            current_msg.clear();
            ++count;
        }
    };

    while (std::getline(in, line)) {
        if (line.starts_with("From ") && !current_msg.empty()) {
            flush_msg();
            continue;
        }
        if (line.starts_with("From ") && current_msg.empty()) {
            continue; // Skip mbox envelope separator line
        }
        if (line.starts_with(">From ")) {
            line.erase(0, 1); // Unescape mboxo quoting
        }
        current_msg += line;
        current_msg.push_back('\n');
    }
    flush_msg();
    return count;
}

void report(const char* app, const fs::path& in, const fs::path& out, bool verbose) {
    if (verbose) std::cout << "[" << app << "] " << in.filename().string() << " -> " << out.filename().string() << "\n";
}

bool is_convertible(const fs::path& p) {
    static const std::vector<std::string> kExts{".docx", ".txt", ".md", ".csv", ".tsv", ".xlsx", ".mbox", ".eml"};
    return std::find(kExts.begin(), kExts.end(), to_lower(p.extension().string())) != kExts.end();
}

bool write_text(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    return !out.fail();
}

// The other direction: turns a .bos container into a file other programs can open
int export_container(const fs::path& in, const fs::path& out, const std::string& password) {
    const auto header = bos::core::IGDCCodecBridge::read_header(in);
    if (!header) { std::cerr << "Not a .bos file: " << in.string() << "\n"; return 1; }
    if (header->codec == bos::core::PayloadCodec::IGDC && !bos::core::IGDCCodecBridge::has_igdc_engine()) {
        std::cerr << in.string() << " uses IGDC compression. This bos-cli was built without BriansDB and cannot read it.\n";
        return 1;
    }
    const std::string ext = to_lower(out.extension().string());
    const auto load = [&](bos::core::DocumentBase& doc) {
        const bool ok = bos::core::IGDCCodecBridge::load_document(doc, in);
        if (!ok) std::cerr << "Could not read " << in.string() << (header->flags & 2 ? " (wrong or missing --password?)" : " (damaged file?)") << "\n";
        return ok;
    };
    const auto finish = [&](bool ok) {
        if (!ok) std::cerr << "Could not write " << out.string() << "\n";
        else std::cout << in.filename().string() << " -> " << out.string() << "\n";
        return ok ? 0 : 1;
    };

    switch (header->doc_type) {
        case bos::core::DocumentType::Word: {
            bos::word::WordDocument doc;
            if (!load(doc)) return 1;
            const std::string text = doc.buffer().str();
            if (ext == ".docx") return finish(bos::formats::OpenXml::export_docx(doc, out));
            if (ext == ".pdf") return finish(bos::formats::PDFExporter::export_word(doc.metadata().title, text, out));
            if (ext == ".html") return finish(write_text(out, bos::word::HtmlExporter::to_html5(text, doc.metadata().title)));
            if (ext == ".md" || ext == ".txt") return finish(write_text(out, text));
            std::cerr << "A BriansWord file can become .docx, .pdf, .html, .md or .txt\n";
            return 1;
        }
        case bos::core::DocumentType::Sheets: {
            bos::sheets::WorkbookDocument wb;
            if (!load(wb)) return 1;
            if (ext == ".xlsx") return finish(bos::formats::OpenXml::export_xlsx(wb, out));
            if (ext == ".csv" || ext == ".tsv") return finish(bos::sheets::CsvCodec::write_file(out, wb.workbook().active_sheet().store, ext == ".tsv" ? '\t' : ','));
            std::cerr << "A BriansSheets file can become .xlsx, .csv or .tsv\n";
            return 1;
        }
        case bos::core::DocumentType::Slides: {
            bos::slides::SlideDeckDocument deck;
            if (!load(deck)) return 1;
            const auto styles = bos::slides::styles_from_properties(deck);
            if (ext == ".pdf") return finish(bos::formats::PDFExporter::export_slides(deck, styles, out));
            if (ext == ".html") return finish(bos::slides::SlideHtmlExporter::export_file(out, deck, bos::slides::notes_from_properties(deck), styles));
            std::cerr << "A BriansSlides file can become .pdf or .html\n";
            return 1;
        }
        case bos::core::DocumentType::Mail: {
            bos::mail::MailStoreDocument store;
            store.set_encryption_key(password);
            if (!load(store)) return 1;
            if (ext != ".mbox") { std::cerr << "A BriansMail file can become .mbox\n"; return 1; }
            std::string mbox;
            for (const auto& m : store.messages()) {
                mbox += "From MAILER-DAEMON Thu Jan  1 00:00:00 1970\n";
                std::istringstream lines(bos::mail::MIMEParser::build_rfc5322(m, true));
                for (std::string line; std::getline(lines, line);) {
                    if (line.ends_with('\r')) line.pop_back();
                    if (std::string_view(line).substr(std::min(line.find_first_not_of('>'), line.size())).starts_with("From ")) line.insert(0, ">");
                    mbox += line + "\n";
                }
                mbox += "\n";
            }
            return finish(write_text(out, mbox));
        }
    }
    std::cerr << "Unknown document type in " << in.string() << "\n";
    return 1;
}

bool convert_single_file(const fs::path& input_path, const fs::path& output_dir, bool verbose) {
    if (!fs::exists(input_path) || !fs::is_regular_file(input_path)) return false;

    const std::string ext = to_lower(input_path.extension().string());
    fs::path out_path = output_dir.empty()
        ? input_path
        : (output_dir / input_path.filename());
    out_path.replace_extension(".bos");

    if (ext == ".docx" || ext == ".txt" || ext == ".md") {
        bos::word::WordDocument doc;
        if (ext == ".docx") {
            if (!bos::formats::OpenXml::import_docx(input_path, doc)) return false;
        } else {
            doc.buffer() = bos::word::PieceTable(read_entire_file(input_path));
        }
        doc.metadata().title = input_path.stem().string();
        if (!bos::core::IGDCCodecBridge::save_document(doc, out_path)) return false;
        report("Word", input_path, out_path, verbose);
        return true;
    }

    if (ext == ".csv" || ext == ".tsv" || ext == ".xlsx") {
        bos::sheets::WorkbookDocument wb;
        if (ext == ".xlsx") {
            if (!bos::formats::OpenXml::import_xlsx(input_path, wb)) return false;
        } else {
            std::vector<std::vector<std::string>> grid;
            if (!bos::sheets::CsvCodec::read_file_grid(input_path, grid, ext == ".tsv" ? '\t' : ',')) return false;
            bos::sheets::CsvCodec::load_grid(wb.workbook().active_sheet().store, grid);
        }
        wb.metadata().title = input_path.stem().string();
        if (!bos::core::IGDCCodecBridge::save_document(wb, out_path)) return false;
        report("Sheets", input_path, out_path, verbose);
        return true;
    }

    if (ext == ".mbox" || ext == ".eml") {
        bos::mail::MailStoreDocument mail_store;
        if (ext == ".mbox") {
            if (ingest_mbox_file(input_path, mail_store) == 0) return false;
        } else {
            std::string raw = read_entire_file(input_path);
            if (raw.empty()) return false;
            mail_store.ingest_raw_mime(raw);
        }

        mail_store.metadata().title = input_path.stem().string();
        if (!bos::core::IGDCCodecBridge::save_document(mail_store, out_path)) return false;

        report("Mail", input_path, out_path, verbose);
        return true;
    }

    return false;
}

void print_usage() {
    std::cout << "bos-cli " BOS_VERSION " - BriansOfficeSuite document converter\n"
              << "Usage:\n"
              << "  bos-cli [--out <dir>] [--recursive] [--quiet] <file_or_dir> [...]   convert to .bos\n"
              << "  bos-cli --export [--password <pw>] <file.bos> <output file>         convert from .bos\n\n"
              << "To .bos:\n"
              << "  .docx, .md, .txt    -> BriansWord\n"
              << "  .xlsx, .csv, .tsv   -> BriansSheets\n"
              << "  .mbox, .eml         -> BriansMail\n"
              << "From .bos (chosen by the output file's extension):\n"
              << "  BriansWord          -> .docx, .pdf, .html, .md, .txt\n"
              << "  BriansSheets        -> .xlsx, .csv, .tsv\n"
              << "  BriansSlides        -> .pdf, .html\n"
              << "  BriansMail          -> .mbox\n\n"
              << "Exit status is 1 if any file could not be converted.\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 0;
    }

    fs::path output_dir;
    bool recursive = false;
    bool exporting = false;
    std::string password;
    bool verbose = true;
    std::vector<fs::path> inputs;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "-h" || arg == "--help") {
            print_usage();
            return 0;
        } else if (arg == "--version") {
            std::cout << "bos-cli " BOS_VERSION "\n";
            return 0;
        } else if (arg == "--export") {
            exporting = true;
        } else if (arg == "--password" && i + 1 < argc) {
            password = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            output_dir = argv[++i];
        } else if (arg == "-r" || arg == "--recursive") {
            recursive = true;
        } else if (arg == "-q" || arg == "--quiet") {
            verbose = false;
        } else if (arg.starts_with("--")) {
            std::cerr << "Unknown or incomplete option: " << arg << "\n";
            return 2;
        } else {
            inputs.emplace_back(arg);
        }
    }

    if (!output_dir.empty()) {
        std::error_code ec;
        fs::create_directories(output_dir, ec);
    }

    if (exporting) {
        if (inputs.size() != 2) { std::cerr << "--export needs one .bos file and one output file\n"; return 2; }
        return export_container(inputs[0], inputs[1], password);
    }

    size_t converted = 0;
    size_t failed = 0;
    const auto convert = [&](const fs::path& p) {
        if (convert_single_file(p, output_dir, verbose)) { ++converted; return; }
        ++failed;
        std::cerr << "Could not convert " << p.string() << "\n";
    };
    for (const auto& target : inputs) {
        if (!fs::is_directory(target)) { convert(target); continue; }
        // Files of other kinds inside a directory are skipped
        std::vector<fs::path> found;
        if (recursive) { for (const auto& e : fs::recursive_directory_iterator(target)) if (e.is_regular_file() && is_convertible(e.path())) found.push_back(e.path()); }
        else { for (const auto& e : fs::directory_iterator(target)) if (e.is_regular_file() && is_convertible(e.path())) found.push_back(e.path()); }
        std::sort(found.begin(), found.end());
        for (const auto& p : found) convert(p);
    }

    if (verbose) {
        std::cout << converted << " file(s) converted";
        if (failed > 0) std::cout << ", " << failed << " failed";
        std::cout << ".\n";
    }
    return failed == 0 ? 0 : 1;
}
