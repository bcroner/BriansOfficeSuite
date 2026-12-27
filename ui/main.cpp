#include <cassert>
#include <cstdlib>
#include <iostream>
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

    bos::word::WordDocument word_doc("Line1\nLine2");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Caret starts at index 0 ("Line1\nLine2"). Move Right x4 -> col 4, then Down -> col 4 of "Line2" (index 10)
    for (int i = 0; i < 4; ++i) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CursorRight, 0, 0, 0, 0});
    }
    assert(shell.word_caret_position() == 4);

    shell.handle_triados_event({bos::ui::TriadEventKind::CursorDown, 0, 0, 0, 0});
    assert(shell.word_caret_position() == 10);

    // 2. Type 'X' mid-line -> "Line1\nLineX2", then verify Undo restores "Line1\nLine2"
    shell.handle_triados_event({bos::ui::TriadEventKind::CharInput, 0, 0, 0, 'X'});
    assert(word_doc.buffer().str() == "Line1\nLineX2");
    assert(shell.word_undo());
    assert(word_doc.buffer().str() == "Line1\nLine2");

    // 3. Render TriadOS frame and verify blinking cyan insertion caret (0xFF00E5FF) is drawn at col 4, row 1
    // Row 1 y = 72 + 18 = 90; Col 4 x = 28 + 4 * 8 = 60
    auto& fb = shell.render_triados_frame();
    const uint32_t caret_pixel = fb.data()[92 * fb.width() + 60];
    assert(caret_pixel == 0xFF00E5FFU);

    std::cout << "BriansOfficeSuite v1.9.0: BriansWord insertion caret & arrow-key navigation verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
