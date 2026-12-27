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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.30.0 Multi-Sheet XLOOKUP");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Create "Catalog" tab (index 1) and populate part SKU table A1:C3
    const size_t cat_idx = shell.add_sheet_tab("Catalog");
    assert(cat_idx == 1);
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("SKU"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("PartName"));
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("CostUSD"));

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("ENG-01"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("Methalox Turbopump"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("85000"));

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("TNK-02"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("Carbon Overwrap Tank"));
    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("42000"));

    // 2. Switch back to Sheet1 (index 0) and run cross-tab =XLOOKUP(...) and =VLOOKUP(...)
    assert(shell.select_sheet_tab(0));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("ENG-01"));

    // Cross-sheet =XLOOKUP(A2, Catalog!A2:A3, Catalog!B2:B3, "Missing") -> "Methalox Turbopump"
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=XLOOKUP(A2, Catalog!A2:A3, Catalog!B2:B3, \"Missing\")"));
    const auto& s1 = shell.workbook().active_sheet().store;
    assert(std::get<std::string>(s1.get_cell(1, 1)) == "Methalox Turbopump");

    // Cross-sheet =VLOOKUP("TNK-02", Catalog!A2:C3, 3, FALSE) -> 42000
    shell.select_sheet_cell(2, 1); // C2
    assert(shell.commit_formula_bar("=VLOOKUP(\"TNK-02\", Catalog!A2:C3, 3, FALSE)"));
    assert(std::abs(std::get<double>(s1.get_cell(2, 1)) - 42000.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.30.0: Multi-Sheet Cross-Table XLOOKUP & VLOOKUP verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
