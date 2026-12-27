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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.66.0 MOD POWER SQRT ABS");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    // 1. =ABS(-42.5) -> 42.5
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("-42.5"));
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=ABS(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 42.5) < 1e-9);

    // 2. =SQRT(144) -> 12.0
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=SQRT(144)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 12.0) < 1e-9);

    // 3. =POWER(2, 10) -> 1024.0
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=POWER(2, 10)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 1024.0) < 1e-9);

    // 4. =MOD(17, 5) -> 2.0 and =MOD(-17, 5) -> 3.0 (Excel floor convention)
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=MOD(17, 5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - 2.0) < 1e-9);

    shell.select_sheet_cell(1, 4); // B5
    assert(shell.commit_formula_bar("=MOD(-17, 5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 3.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.66.0: BriansSheets MOD, POWER, SQRT, & ABS verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
