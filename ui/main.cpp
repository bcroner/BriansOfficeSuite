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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.27.0 XLOOKUP & VLOOKUP");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed lookup table in A1:C4 (SKU | Component | Mass_kg)
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("SKU"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Component"));
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("Mass_kg"));

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("ENG-01"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("Raptor Vac"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("1650"));

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("TNK-02"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("Cryo Dome"));
    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("4200"));

    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("AVI-03"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("Flight Computer"));
    shell.select_sheet_cell(2, 3); assert(shell.commit_formula_bar("45"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. Verify =VLOOKUP("TNK-02", A2:C4, 3, FALSE) -> 4200
    shell.select_sheet_cell(4, 1); // E2
    assert(shell.commit_formula_bar("=VLOOKUP(\"TNK-02\", A2:C4, 3, FALSE)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 1)) - 4200.0) < 1e-9);

    // 3. Verify =XLOOKUP("AVI-03", A2:A4, B2:B4, "Missing") -> "Flight Computer"
    shell.select_sheet_cell(4, 2); // E3
    assert(shell.commit_formula_bar("=XLOOKUP(\"AVI-03\", A2:A4, B2:B4, \"Missing\")"));
    assert(std::get<std::string>(st.get_cell(4, 2)) == "Flight Computer");

    // 4. Verify =XLOOKUP("UNKNOWN", A2:A4, B2:B4, "Not Found") -> "Not Found" fallback
    shell.select_sheet_cell(4, 3); // E4
    assert(shell.commit_formula_bar("=XLOOKUP(\"UNKNOWN\", A2:A4, B2:B4, \"Not Found\")"));
    assert(std::get<std::string>(st.get_cell(4, 3)) == "Not Found");

    std::cout << "BriansOfficeSuite v2.27.0: BriansSheets XLOOKUP & VLOOKUP Cross-Table Functions verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
