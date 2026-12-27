#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <variant>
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

    bos::word::WordDocument word_doc("Report");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // Advance Word caret to end of "Report" (6 chars)
    for (int i = 0; i < 6; ++i) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CursorRight, 0, 0, 0, 0, 0, 0});
    }

    // 1. Enable Split-Pane Mode (Left = Word, Right = Sheets) -> Left pane focused initially
    shell.enable_split_pane(bos::ui::ActiveApp::Word, bos::ui::ActiveApp::Sheets);
    assert(shell.is_split_pane_enabled());
    assert(!shell.is_right_pane_focused());
    assert(shell.focused_split_app() == bos::ui::ActiveApp::Word);

    // Typing routes directly into Left Pane (BriansWord)
    assert(shell.handle_split_pane_text_input(" + telemetry"));
    assert(word_doc.buffer().str() == "Report + telemetry");

    // 2. Toggle focus (Tab) to Right Pane (BriansSheets) and type into cell B2
    shell.toggle_split_pane_focus();
    assert(shell.is_right_pane_focused());
    assert(shell.focused_split_app() == bos::ui::ActiveApp::Sheets);

    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar(""));
    assert(shell.handle_split_pane_text_input("42"));
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(1, 1)) - 42.0) < 1e-9);

    // Render TriadOS framebuffer and verify emerald active-focus border (0xFF34D399) on Right Pane (x = 642, y = 56)
    auto& fb_right = shell.render_triados_frame();
    assert(fb_right.data()[56 * fb_right.width() + 642] == 0xFF34D399U);

    // 3. Simulate mouse click on Left Pane (x = 200) -> switches focus back to Left Pane
    shell.focus_split_pane_at_x(200, 1280);
    assert(!shell.is_right_pane_focused());
    assert(shell.focused_split_app() == bos::ui::ActiveApp::Word);

    auto& fb_left = shell.render_triados_frame();
    assert(fb_left.data()[56 * fb_left.width() + 24] == 0xFF34D399U);

    std::cout << "BriansOfficeSuite v2.26.0: Interactive Dual-Pane Focus Switching (Tab / Click) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
