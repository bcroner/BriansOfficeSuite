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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.57.0 NPV IRR PMT FV PV");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed cash flows {-10000, 3000, 4200, 6800} in A2:A5
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("CashFlow"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("-10000"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("3000"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("4200"));
    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("6800"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. =NPV(0.10, A3:A5) -> 3000/1.1 + 4200/1.21 + 6800/1.331 = 11307.2877535...
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=NPV(0.10, A3:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 11307.2877535) < 1e-4);

    // 3. =IRR(A2:A5) -> ~0.1634056 (16.34%)
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=IRR(A2:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 0.1634056) < 1e-4);

    // 4. =PMT(0.06/12, 60, 20000) -> -386.65603...
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=PMT(0.005, 60, 20000)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - (-386.65603)) < 1e-4);

    // 5. =FV(0.05, 10, -1000) -> 12577.8925355...
    shell.select_sheet_cell(1, 4); // B5
    assert(shell.commit_formula_bar("=FV(0.05, 10, -1000)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 12577.8925355) < 1e-4);

    // 6. =PV(0.05, 10, -1000) -> 7721.734929...
    shell.select_sheet_cell(1, 5); // B6
    assert(shell.commit_formula_bar("=PV(0.05, 10, -1000)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 5)) - 7721.734929) < 1e-4);

    std::cout << "BriansOfficeSuite v2.57.0: BriansSheets NPV, IRR, PMT, FV, & PV verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
