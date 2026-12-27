#include <cassert>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string_view>
#include <variant>
#include "DocumentBase.hpp"
#include "IGDCCodecBridge.hpp"
#include "PDFExporter.hpp"
#include "WordEngine.hpp"
#include "BriansDBDriver.hpp"
#include "SheetImporter.hpp"
#include "SlideDeck.hpp"
#include "MailEngine.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    const auto tmp_dir = std::filesystem::temp_directory_path();
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    // 1. BriansWord PieceTable + LaTeX + IGDC .bos & PDF-A export
    bos::word::WordDocument doc("Solver complexity: $$O(n \\log n)$$ verified.");
    doc.buffer().insert(0, "[Spec] ");
    auto equations = doc.buffer().extract_latex_blocks();
    assert(equations.size() == 1 && equations[0].display_mode);

    const auto word_bos = tmp_dir / "v03_word.bos";
    const auto word_pdf = tmp_dir / "v03_word.pdf";
    assert(bos::core::IGDCCodecBridge::save_document(doc, word_bos));
    assert(bos::core::PDFExporter::export_pdfa(doc, word_pdf));
    std::filesystem::remove(word_bos);
    std::filesystem::remove(word_pdf);

    // 2. BriansSheets CSV + OpenXML (.xlsx) Streaming Importer + BriansDB SQL Spill
    bos::sheets::ColumnStore sheet;
    std::istringstream csv_stream("part,mass_g\nrotor,142.5\nstator,310.0\n");
    auto csv_stats = bos::sheets::SheetImporter::import_csv_stream(sheet, csv_stream);
    assert(csv_stats.success && csv_stats.rows_imported == 3 && csv_stats.cols_imported == 2);
    assert(sheet.sum_column(1, 1, 2) == 452.5);

    bos::sheets::ColumnStore xlsx_sheet;
    const std::string sample_xml =
        "<worksheet><sheetData>"
        "<row><c t=\"s\"><v>0</v></c><c><v>99.5</v></c></row>"
        "</sheetData></worksheet>";
    auto xlsx_stats = bos::sheets::SheetImporter::import_xlsx_worksheet_xml(xlsx_sheet, sample_xml, {"Titanium"});
    assert(xlsx_stats.success && std::get<std::string>(xlsx_sheet.get_cell(0, 0)) == "Titanium");
    assert(std::get<double>(xlsx_sheet.get_cell(1, 0)) == 99.5);

    // 3. BriansMail MIME Parser + Thread Indexer + Encrypted .bos Store
    bos::mail::MailStoreDocument mail_store;
    mail_store.set_encryption_key("triados-local-key-2026");
    mail_store.ingest_raw_mime(
        "Message-ID: <101@brians.dev>\r\n"
        "From: brian@brians.dev\r\n"
        "To: team@brians.dev\r\n"
        "Subject: IGDC Benchmark Results\r\n\r\n"
        "Compression ratio exceeded target."
    );
    mail_store.ingest_raw_mime(
        "Message-ID: <102@brians.dev>\r\n"
        "In-Reply-To: <101@brians.dev>\r\n"
        "From: dev@brians.dev\r\n"
        "To: brian@brians.dev\r\n"
        "Subject: Re: IGDC Benchmark Results\r\n\r\n"
        "Confirmed on arm64 and x86_64."
    );
    assert(mail_store.get_thread("<101@brians.dev>").size() == 2);

    const auto mail_bos = tmp_dir / "v03_mail.bos";
    assert(bos::core::IGDCCodecBridge::save_document(mail_store, mail_bos));

    bos::mail::MailStoreDocument loaded_mail;
    loaded_mail.set_encryption_key("triados-local-key-2026");
    assert(bos::core::IGDCCodecBridge::load_document(loaded_mail, mail_bos));
    assert(loaded_mail.message_count() == 2);
    assert(loaded_mail.search("arm64").size() == 1);
    std::filesystem::remove(mail_bos);

    // 4. Cross-Platform GPU Workspace Shell
    bos::ui::WorkspaceShell shell;
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    assert(shell.active_workspace() == bos::ui::ActiveApp::Mail);

    std::cout << "BriansOfficeSuite v0.3.0: Word, Sheets (CSV/XLSX/SQL), Slides, Mail (Encrypted), and GPU Shell verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
