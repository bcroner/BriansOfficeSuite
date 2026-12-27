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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.51.0 RANK LARGE SMALL");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed thrust readings {420, 510, 390, 640, 480} in A2:A6
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Thrust_kN"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("420"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("510"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("390"));
    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("640"));
    shell.select_sheet_cell(0, 5); assert(shell.commit_formula_bar("480"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. =LARGE(A2:A6, 2) -> 510
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=LARGE(A2:A6, 2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 510.0) < 1e-9);

    // 3. =SMALL(A2:A6, 2) -> 420
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=SMALL(A2:A6, 2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 420.0) < 1e-9);

    // 4. =RANK(510, A2:A6) -> 2 (descending: 640 is #1, 510 is #2)
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=RANK(510, A2:A6)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - 2.0) < 1e-9);

    // 5. =RANK(510, A2:A6, 1) -> 4 (ascending: 390, 420, 480, 510)
    shell.select_sheet_cell(1, 4); // B5
    assert(shell.commit_formula_bar("=RANK(510, A2:A6, 1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 4.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.51.0: BriansSheets RANK, LARGE, & SMALL verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
