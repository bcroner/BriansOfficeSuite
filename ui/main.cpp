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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.32.0 Multi-Sheet SUMIFS & COUNTIFS");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Create "Telemetry" tab (index 1) and seed multi-criteria rows (Vehicle | Status | Mass_kg)
    const size_t tel_idx = shell.add_sheet_tab("Telemetry");
    assert(tel_idx == 1);
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Vehicle"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Status"));
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("Mass_kg"));

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Falcon"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("Nominal"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("150"));

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Falcon"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("Nominal"));
    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("250"));

    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("Falcon"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("Hold"));
    shell.select_sheet_cell(2, 3); assert(shell.commit_formula_bar("90"));

    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("Starship"));
    shell.select_sheet_cell(1, 4); assert(shell.commit_formula_bar("Nominal"));
    shell.select_sheet_cell(2, 4); assert(shell.commit_formula_bar("500"));

    // 2. Switch back to Sheet1 (index 0) and run cross-tab =SUMIFS(...) & =COUNTIFS(...)
    assert(shell.select_sheet_tab(0));
    const auto& s1 = shell.workbook().active_sheet().store;

    // Cross-sheet =SUMIFS(Telemetry!C2:C5, Telemetry!A2:A5, "Falcon", Telemetry!B2:B5, "Nominal") -> 150 + 250 = 400
    shell.select_sheet_cell(0, 1); // A2
    assert(shell.commit_formula_bar("=SUMIFS(Telemetry!C2:C5, Telemetry!A2:A5, \"Falcon\", Telemetry!B2:B5, \"Nominal\")"));
    assert(std::abs(std::get<double>(s1.get_cell(0, 1)) - 400.0) < 1e-9);

    // Cross-sheet =COUNTIFS(Telemetry!A2:A5, "Falcon", Telemetry!C2:C5, ">100") -> 2 rows (150 and 250)
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=COUNTIFS(Telemetry!A2:A5, \"Falcon\", Telemetry!C2:C5, \">100\")"));
    assert(std::abs(std::get<double>(s1.get_cell(1, 1)) - 2.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.32.0: Multi-Sheet Cross-Table SUMIFS & COUNTIFS verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
