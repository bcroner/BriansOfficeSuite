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

    bos::word::WordDocument word_doc("TriadOS microkernel achieves zero-copy IPC across workspaces.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Live Word Count, Character Count, & Reading Time Status Bar
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto wstats = shell.compute_word_stats();
    assert(wstats.words == 7);
    assert(wstats.chars_with_spaces == 61);
    assert(wstats.reading_seconds >= 2);
    auto& word_fb = shell.render_triados_frame();
    assert(word_fb.width() == 1280 && word_fb.height() == 800);

    // 2. Verify BriansSheets Cell Formatting & Number Styles ($, %, Scientific, Decimals)
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("1250.5"));
    shell.set_selection_number_format({bos::sheets::NumberStyleKind::Currency, 2, '$'});
    assert(shell.format_sheet_cell_display(0, 0, 0) == "$1,250.50");
    shell.adjust_selection_decimal_places(1);
    assert(shell.format_sheet_cell_display(0, 0, 0) == "$1,250.500");

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("0.854"));
    shell.set_selection_number_format({bos::sheets::NumberStyleKind::Percentage, 2, '$'});
    assert(shell.format_sheet_cell_display(0, 0, 1) == "85.40%");

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("14800"));
    shell.set_selection_number_format({bos::sheets::NumberStyleKind::Scientific, 2, '$'});
    assert(shell.format_sheet_cell_display(0, 0, 2) == "1.48e+04");

    // 3. Verify Frozen Panes + PageDown / PageUp Viewport Scrolling
    shell.set_frozen_panes(1, 0);
    shell.scroll_sheet_viewport(0, 10); // PageDown (+10 rows)
    assert((shell.resolve_viewport_cell(0, 0) == std::pair<uint32_t, size_t>{0, 0})); // Frozen header row
    assert((shell.resolve_viewport_cell(0, 1) == std::pair<uint32_t, size_t>{0, 11})); // Scrolled body row
    shell.scroll_sheet_viewport(0, -10); // PageUp (-10 rows)
    assert((shell.resolve_viewport_cell(0, 1) == std::pair<uint32_t, size_t>{0, 1}));

    std::cout << "BriansOfficeSuite v2.16.0: Word Stats Bar, Sheet Number Styles, & PageUp/PageDown Scroll verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
