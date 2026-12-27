#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.7.0 Multi-Column Sort & Auto-Filter");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // Row 0: Headers (Category, Material, Density)
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Category"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Material"));
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("Density"));

    // Row 1: Composite | Carbon-Epoxy | 1.60
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Composite"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("Carbon-Epoxy"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("1.60"));

    // Row 2: Alloy | Ti-6Al-4V | 4.43
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Alloy"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("Ti-6Al-4V"));
    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("4.43"));

    // Row 3: Alloy | Inconel-718 | 8.19
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("Alloy"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("Inconel-718"));
    shell.select_sheet_cell(2, 3); assert(shell.commit_formula_bar("8.19"));

    // 1. Multi-Column Sort: Primary Col 0 (Category A->Z), Secondary Col 2 (Density Z->A)
    assert(shell.sort_active_sheet({{0, true}, {2, false}}, true));
    const auto& st = shell.workbook().active_sheet().store;
    assert(std::get<std::string>(st.get_cell(0, 0)) == "Category");
    assert(std::get<std::string>(st.get_cell(1, 1)) == "Inconel-718");
    assert(std::get<std::string>(st.get_cell(1, 2)) == "Ti-6Al-4V");
    assert(std::get<std::string>(st.get_cell(1, 3)) == "Carbon-Epoxy");

    // 2. Auto-Filter Col 0 by "Alloy" -> keeps Header (0) + rows 1 and 2
    shell.set_sheet_auto_filter(0, "Alloy");
    const auto vis = shell.visible_sheet_rows(4);
    assert(vis.size() == 3);
    assert(vis[0] == 0 && vis[1] == 1 && vis[2] == 2);

    shell.clear_sheet_auto_filter();
    assert(shell.visible_sheet_rows(4).size() == 4);

    std::cout << "BriansOfficeSuite v2.7.0: Multi-Column Sorting & Auto-Filter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
