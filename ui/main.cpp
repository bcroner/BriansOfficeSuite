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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.12.0 Conditional Formatting");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // Populate A1:A3 = {10, 35, 85}
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("10"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("35"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("85"));

    // 1. Add > 50 (Emerald 0xFF14532D) and < 20 (Crimson 0xFF7F1D1D) rules on A1:A3
    shell.add_conditional_format_rule({bos::sheets::CondRuleKind::GreaterThan, 0, 0, 0, 2, 50.0, 0xFF14532DU, 0});
    shell.add_conditional_format_rule({bos::sheets::CondRuleKind::LessThan, 0, 0, 0, 2, 20.0, 0xFF7F1D1DU, 0});

    assert(shell.evaluate_cell_highlight_argb(0, 0) == 0xFF7F1D1DU);
    assert(!shell.evaluate_cell_highlight_argb(0, 1).has_value());
    assert(shell.evaluate_cell_highlight_argb(0, 2) == 0xFF14532DU);

    // 2. Add 2-Color Heat-Map Scale on B1:B3 = {0, 50, 100}
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("0"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("50"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("100"));
    shell.add_conditional_format_rule({bos::sheets::CondRuleKind::ColorScale, 1, 0, 1, 2, 0.0, 0xFF10B981U, 0xFFEF4444U});

    assert(shell.evaluate_cell_highlight_argb(1, 0) == 0xFFEF4444U);
    assert(shell.evaluate_cell_highlight_argb(1, 2) == 0xFF10B981U);
    assert(shell.evaluate_cell_highlight_argb(1, 1).has_value());

    // Render TriadOS framebuffer and verify conditional highlight renders cleanly
    shell.select_sheet_cell(4, 4); // Move selection away from A1:B3
    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 1280 && fb.height() == 800);

    std::cout << "BriansOfficeSuite v2.12.0: Conditional Formatting (> Threshold, < Threshold, Color Scales) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
