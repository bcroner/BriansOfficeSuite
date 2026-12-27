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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.64.0 COUNTBLANK COUNTA PROPER EXACT REPT");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    // 1. Populate A1:A5 with 3 non-empty cells (A1, A3, A5) and 2 blank cells (A2, A4)
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("falcon heavy")); // A1
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("420"));          // A3
    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("Nominal"));      // A5

    // =COUNTBLANK(A1:A5) -> 2.0
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=COUNTBLANK(A1:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 2.0) < 1e-9);

    // =COUNTA(A1:A5) -> 3.0
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=COUNTA(A1:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 3.0) < 1e-9);

    // 2. =PROPER(A1) -> "Falcon Heavy"
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=PROPER(A1)"));
    assert(std::get<std::string>(st.get_cell(1, 2)) == "Falcon Heavy");

    // 3. =EXACT(B3, "Falcon Heavy") -> 1.0, =EXACT(B3, "falcon heavy") -> 0.0
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=EXACT(B3, \"Falcon Heavy\")"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 4); // B5
    assert(shell.commit_formula_bar("=EXACT(B3, \"falcon heavy\")"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 0.0) < 1e-9);

    // 4. =REPT("GO-", 3) -> "GO-GO-GO-"
    shell.select_sheet_cell(2, 0); // C1
    assert(shell.commit_formula_bar("=REPT(\"GO-\", 3)"));
    assert(std::get<std::string>(st.get_cell(2, 0)) == "GO-GO-GO-");

    std::cout << "BriansOfficeSuite v2.64.0: COUNTBLANK, COUNTA, PROPER, EXACT, & REPT verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
