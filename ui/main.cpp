#include <cassert>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.59.0 TRIM SUBSTITUTE REPLACE");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    const auto& st = shell.workbook().active_sheet().store;

    // 1. =TRIM(A1) -> collapses leading, trailing, and repeated internal spaces
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("   Falcon   Heavy   Block-5  "));
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=TRIM(A1)"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "Falcon Heavy Block-5");

    // 2. =SUBSTITUTE(B1, "Heavy", "9") -> "Falcon 9 Block-5"
    shell.select_sheet_cell(2, 0); // C1
    assert(shell.commit_formula_bar("=SUBSTITUTE(B1, \"Heavy\", \"9\")"));
    assert(std::get<std::string>(st.get_cell(2, 0)) == "Falcon 9 Block-5");

    // 3. =SUBSTITUTE("v1-v1-v1", "v1", "v2", 2) -> "v1-v2-v1" (2nd instance only)
    shell.select_sheet_cell(3, 0); // D1
    assert(shell.commit_formula_bar("=SUBSTITUTE(\"v1-v1-v1\", \"v1\", \"v2\", 2)"));
    assert(std::get<std::string>(st.get_cell(3, 0)) == "v1-v2-v1");

    // 4. =REPLACE("B1058-A", 7, 1, "B") -> "B1058-B"
    shell.select_sheet_cell(4, 0); // E1
    assert(shell.commit_formula_bar("=REPLACE(\"B1058-A\", 7, 1, \"B\")"));
    assert(std::get<std::string>(st.get_cell(4, 0)) == "B1058-B");

    std::cout << "BriansOfficeSuite v2.59.0: BriansSheets TRIM, SUBSTITUTE, & REPLACE verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
