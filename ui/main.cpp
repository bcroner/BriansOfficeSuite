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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.84.0 ISTEXT ISNONTEXT N");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Starship")); // A1 = "Starship"
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("42.5"));     // A2 = 42.5
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("TRUE"));     // A3 = "TRUE" (A4 stays blank)

    // 1. =ISTEXT(A1) -> 1.0, =ISTEXT(A2) -> 0.0
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=ISTEXT(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("=ISTEXT(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 0.0) < 1e-9);

    // 2. =ISNONTEXT(A2) -> 1.0, =ISNONTEXT(A4) -> 1.0, =ISNONTEXT(A1) -> 0.0
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("=ISNONTEXT(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("=ISNONTEXT(A4)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 4); assert(shell.commit_formula_bar("=ISNONTEXT(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 0.0) < 1e-9);

    // 3. =N(A2) -> 42.5, =N(A1) -> 0.0, =N(A3) -> 1.0
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=N(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 42.5) < 1e-9);

    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=N(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 0.0) < 1e-9);

    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("=N(A3)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 2)) - 1.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.84.0: BriansSheets ISTEXT, ISNONTEXT, & N verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
