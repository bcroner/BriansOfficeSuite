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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.37.0 IF & IFERROR Formulas");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed chamber pressure readings in A2:A3
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("ChamberPSI"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("145")); // > 100 -> Pass
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("82"));  // <= 100 -> Hold

    const auto& st = shell.workbook().active_sheet().store;

    // 2. =IF(A2>100, "Pass", "Hold") -> "Pass"
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=IF(A2>100, \"Pass\", \"Hold\")"));
    assert(std::get<std::string>(st.get_cell(1, 1)) == "Pass");

    // 3. =IF(A3>100, "Pass", "Hold") -> "Hold"
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=IF(A3>100, \"Pass\", \"Hold\")"));
    assert(std::get<std::string>(st.get_cell(1, 2)) == "Hold");

    // 4. =IFERROR(VLOOKUP(999, A2:B3, 2, FALSE), "Fallback") -> "Fallback"
    shell.select_sheet_cell(2, 1); // C2
    assert(shell.commit_formula_bar("=IFERROR(VLOOKUP(999, A2:B3, 2, FALSE), \"Fallback\")"));
    assert(std::get<std::string>(st.get_cell(2, 1)) == "Fallback");

    // 5. =IFERROR(A2/0, -1) -> -1
    shell.select_sheet_cell(2, 2); // C3
    assert(shell.commit_formula_bar("=IFERROR(A2/0, -1)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 2)) - (-1.0)) < 1e-9);

    std::cout << "BriansOfficeSuite v2.37.0: BriansSheets IF & IFERROR Conditional Formula Functions verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
