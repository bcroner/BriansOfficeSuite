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
#include "WordEngine.hpp"
#include "SheetEngine.cpp"
#include "SheetImporter.hpp"
#include "MailEngine.hpp"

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

bool convert_single_file(const fs::path& input_path, const fs::path& output_dir, bool verbose) {
    if (!fs::exists(input_path) || !fs::is_regular_file(input_path)) return false;

    const std::string ext = to_lower(input_path.extension().string());
    fs::path out_path = output_dir.empty()
        ? input_path
        : (output_dir / input_path.filename());
    out_path.replace_extension(".bos");

    if (ext == ".docx" || ext == ".txt" || ext == ".md") {
        std::string text = (ext == ".docx")
            ? bos::sheets::SheetImporter::extract_docx_text(input_path)
            : read_entire_file(input_path);

        bos::word::WordDocument doc(std::move(text));
        doc.metadata().title = input_path.stem().string();
        if (!bos::core::IGDCCodecBridge::save_document(doc, out_path)) return false;

        if (verbose) {
            std::cout << "[Word]   " << input_path.filename().string() << " -> " << out_path.filename().string() << "\n";
        }
        return true;
    }

    if (ext == ".csv" || ext == ".xlsx") {
        bos::sheets::WorkbookDocument wb;
        if (ext == ".csv") {
            auto st = bos::sheets::SheetImporter::import_csv_file(wb.active_sheet(), input_path);
            if (!st.success) return false;
        } else {
            std::unordered_map<std::string, bos::sheets::ColumnStore> imported;
            auto st = bos::sheets::SheetImporter::import_xlsx_archive(input_path, imported);
            if (!st.success || imported.empty()) return false;
            if (imported.contains("sheet1")) {
                wb.active_sheet() = std::move(imported["sheet1"]);
            } else {
                wb.active_sheet() = std::move(imported.begin()->second);
            }
        }

        wb.metadata().title = input_path.stem().string();
        if (!bos::core::IGDCCodecBridge::save_document(wb, out_path)) return false;

        if (verbose) {
            std::cout << "[Sheets] " << input_path.filename().string() << " -> " << out_path.filename().string() << "\n";
        }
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

        if (verbose) {
            std::cout << "[Mail]   " << input_path.filename().string() << " -> " << out_path.filename().string()
                      << " (" << mail_store.message_count() << " msgs)\n";
        }
        return true;
    }

    return false;
}

void print_usage() {
    std::cout << "bos-cli v1.0.0 - BriansOfficeSuite Batch Document Converter\n"
              << "Usage:\n"
              << "  bos-cli [--out <dir>] [--recursive] [--quiet] <file_or_dir> [...]\n\n"
              << "Supported formats:\n"
              << "  .docx, .md, .txt  -> BriansWord (.bos)\n"
              << "  .xlsx, .csv       -> BriansSheets (.bos)\n"
              << "  .mbox, .eml       -> BriansMail (.bos)\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 0;
    }

    fs::path output_dir;
    bool recursive = false;
    bool verbose = true;
    std::vector<fs::path> inputs;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "-h" || arg == "--help") {
            print_usage();
            return 0;
        } else if (arg == "--out" && i + 1 < argc) {
            output_dir = argv[++i];
        } else if (arg == "-r" || arg == "--recursive") {
            recursive = true;
        } else if (arg == "-q" || arg == "--quiet") {
            verbose = false;
        } else {
            inputs.emplace_back(arg);
        }
    }

    if (!output_dir.empty()) {
        std::error_code ec;
        fs::create_directories(output_dir, ec);
    }

    size_t converted = 0;
    for (const auto& target : inputs) {
        if (fs::is_directory(target)) {
            if (recursive) {
                for (const auto& entry : fs::recursive_directory_iterator(target)) {
                    if (entry.is_regular_file() && convert_single_file(entry.path(), output_dir, verbose)) {
                        ++converted;
                    }
                }
            } else {
                for (const auto& entry : fs::directory_iterator(target)) {
                    if (entry.is_regular_file() && convert_single_file(entry.path(), output_dir, verbose)) {
                        ++converted;
                    }
                }
            }
        } else if (convert_single_file(target, output_dir, verbose)) {
            ++converted;
        }
    }

    if (verbose) {
        std::cout << "Batch complete: " << converted << " file(s) converted to IGDC .bos containers.\n";
    }
    return 0;
}
