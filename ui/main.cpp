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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.80.0 TRUNC INT MROUND");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    // 1. =TRUNC(-8.9) -> -8.0 & =TRUNC(3.14159, 3) -> 3.141
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=TRUNC(-8.9)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - (-8.0)) < 1e-9);

    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=TRUNC(3.14159, 3)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 3.141) < 1e-9);

    // 2. =INT(-8.9) -> -9.0 (rounds down toward -infinity)
    shell.select_sheet_cell(2, 0); // C1
    assert(shell.commit_formula_bar("=INT(-8.9)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - (-9.0)) < 1e-9);

    // 3. =MROUND(10, 3) -> 9.0 & =MROUND(1.3, 0.2) -> 1.4
    shell.select_sheet_cell(3, 0); // D1
    assert(shell.commit_formula_bar("=MROUND(10, 3)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 9.0) < 1e-9);

    shell.select_sheet_cell(4, 0); // E1
    assert(shell.commit_formula_bar("=MROUND(1.3, 0.2)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - 1.4) < 1e-9);

    std::cout << "BriansOfficeSuite v2.80.0: BriansSheets TRUNC, INT, & MROUND verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
