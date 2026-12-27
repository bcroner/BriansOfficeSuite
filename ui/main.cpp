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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.44.0 Date Formulas & Conditional Formatting");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    // 1. Verify DATE, YEAR, MONTH, & DAY in BriansSheets
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=DATE(2026, 12, 27)"));
    assert(std::get<std::string>(st.get_cell(0, 0)) == "2026-12-27");

    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=YEAR(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 2026.0) < 1e-9);

    shell.select_sheet_cell(2, 0); // C1
    assert(shell.commit_formula_bar("=MONTH(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 12.0) < 1e-9);

    shell.select_sheet_cell(3, 0); // D1
    assert(shell.commit_formula_bar("=DAY(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 27.0) < 1e-9);

    // 2. Verify Conditional Cell Formatting (< 100 -> crimson 0xFFEF4444, == "Nominal" -> emerald 0xFF10B981)
    shell.add_conditional_format_rule(0, 1, "<", "100", 0xFFEF4444U);
    shell.add_conditional_format_rule(1, 1, "==", "Nominal", 0xFF10B981U);

    shell.select_sheet_cell(0, 1); // A2
    assert(shell.commit_formula_bar("85"));
    assert(shell.cell_conditional_bg_color(0, 1).value_or(0) == 0xFFEF4444U);

    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("Nominal"));
    assert(shell.cell_conditional_bg_color(1, 1).value_or(0) == 0xFF10B981U);

    // Verify TriadOS framebuffer renders crimson & emerald cell highlights
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[(128 + 28 + 4) * fb.width() + (48 + 4)] == 0xFFEF4444U);
    assert(fb.data()[(128 + 28 + 4) * fb.width() + (48 + 116 + 4)] == 0xFF10B981U);

    std::cout << "BriansOfficeSuite v2.44.0: Date Formulas (DATE/YEAR/MONTH/DAY) & Conditional Formatting verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
