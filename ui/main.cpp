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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.49.0 PERCENTILE MEDIAN STDEV");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed sample dataset {10, 20, 30, 40, 50} in A2:A6
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Latency_ms"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("10"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("20"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("30"));
    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("40"));
    shell.select_sheet_cell(0, 5); assert(shell.commit_formula_bar("50"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. =MEDIAN(A2:A6) -> 30.0
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=MEDIAN(A2:A6)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 30.0) < 1e-9);

    // 3. =PERCENTILE(A2:A6, 0.75) -> 40.0
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=PERCENTILE(A2:A6, 0.75)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 40.0) < 1e-9);

    // 4. =STDEV(A2:A6) -> sqrt(1000 / 4) = sqrt(250) ≈ 15.8113883
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=STDEV(A2:A6)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - std::sqrt(250.0)) < 1e-6);

    std::cout << "BriansOfficeSuite v2.49.0: BriansSheets PERCENTILE, MEDIAN, & STDEV verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
