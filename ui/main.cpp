#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    bool cli_headless = false;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--gui") launch_gui = true;
        else if (arg == "--headless") cli_headless = true;
        else if (arg.starts_with("-psn_")) launch_gui = true;
    }

    if (!cli_headless && !launch_gui) {
        const char* term = std::getenv("TERM");
        if (term == nullptr || std::string_view(term) == "dumb") {
            launch_gui = true;
        }
    }

    bos::word::WordDocument word_doc("Flight Telemetry Summary:\n");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Insert 2x3 Markdown pipe table at end of "Flight Telemetry Summary:\n" (26 chars)
    for (int i = 0; i < 26; ++i) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CursorRight, 0, 0, 0, 0, 0, 0});
    }
    assert(shell.insert_word_table(2, 3));

    const auto tables = shell.parsed_word_tables();
    assert(tables.size() == 1);
    assert(tables[0].headers.size() == 3 && tables[0].headers[0] == "Col 1");
    assert(tables[0].rows.size() == 2 && tables[0].rows[1][2] == "R2C3");

    // 2. Render TriadOS framebuffer and verify blue header bar (0xFF1E3A8A) at y = 344
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[344 * fb.width() + 30] == 0xFF1E3A8AU);

    // 3. Export BriansWord document with vector grid table to PDF and verify vector rect commands ("re S")
    const auto tmp_pdf = std::filesystem::temp_directory_path() / "word_pipe_table.pdf";
    std::filesystem::remove(tmp_pdf);
    assert(shell.export_word_to_pdf(tmp_pdf));
    assert(std::filesystem::exists(tmp_pdf));

    std::ifstream pdf_in(tmp_pdf, std::ios::binary);
    std::string pdf_bytes((std::istreambuf_iterator<char>(pdf_in)), std::istreambuf_iterator<char>());
    assert(pdf_bytes.starts_with("%PDF-1.4"));
    assert(pdf_bytes.find("re S") != std::string::npos);
    assert(pdf_bytes.find("(Col 1)") != std::string::npos);
    assert(pdf_bytes.find("(R2C3)") != std::string::npos);
    std::filesystem::remove(tmp_pdf);

    // 4. Verify Undo removes the inserted Markdown table cleanly
    assert(shell.word_undo());
    assert(shell.parsed_word_tables().empty());

    std::cout << "BriansOfficeSuite v2.15.0: BriansWord Table Insertion & Markdown Pipe-Table Rendering verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
