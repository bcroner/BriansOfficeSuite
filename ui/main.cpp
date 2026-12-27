#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <utility>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.14.0 Freeze Panes");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Select B2 (col 1, row 1) and freeze panes -> freezes Row 0 and Col 0
    shell.select_sheet_cell(1, 1);
    shell.freeze_panes_at_selection();
    assert(shell.frozen_rows() == 1 && shell.frozen_cols() == 1);

    // 2. Scroll viewport by +2 cols and +5 rows -> scroll origin moves to (3, 6)
    shell.scroll_sheet_viewport(2, 5);

    // Visual (0, 0) stays pinned at (0, 0)
    assert((shell.resolve_viewport_cell(0, 0) == std::pair<uint32_t, size_t>{0, 0}));
    // Visual (0, 1) stays in frozen Col 0, scrolled to Row 6
    assert((shell.resolve_viewport_cell(0, 1) == std::pair<uint32_t, size_t>{0, 6}));
    // Visual (1, 0) stays in frozen Row 0, scrolled to Col 3
    assert((shell.resolve_viewport_cell(1, 0) == std::pair<uint32_t, size_t>{3, 0}));
    // Visual (1, 1) resolves to scrolled body cell (3, 6)
    assert((shell.resolve_viewport_cell(1, 1) == std::pair<uint32_t, size_t>{3, 6}));

    // 3. Render TriadOS frame and verify emerald freeze divider line (0xFF34D399) at y = 94 + 28 - 1 = 121
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[121 * fb.width() + 40] == 0xFF34D399U);

    // 4. Unfreeze panes -> resets frozen counts and scroll origin to (0, 0)
    shell.unfreeze_panes();
    assert(shell.frozen_rows() == 0 && shell.frozen_cols() == 0);
    assert((shell.resolve_viewport_cell(1, 1) == std::pair<uint32_t, size_t>{1, 1}));

    std::cout << "BriansOfficeSuite v2.14.0: Freeze Panes (Frozen Header Rows & Columns) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
