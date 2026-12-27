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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.38.0 AND OR NOT Combinators");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed telemetry table (PSI | Status | AbortFlag)
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("PSI"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Status"));
    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("AbortFlag"));

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("145"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("Nominal"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("0"));

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("85"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("Backup"));
    shell.select_sheet_cell(2, 2); assert(shell.commit_formula_bar("1"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. Nested AND + OR + NOT inside =IF(...) -> "Launch"
    shell.select_sheet_cell(3, 1); // D2
    assert(shell.commit_formula_bar("=IF(AND(A2>100, OR(B2=\"Nominal\", NOT(C2=1))), \"Launch\", \"Hold\")"));
    assert(std::get<std::string>(st.get_cell(3, 1)) == "Launch");

    // 3. Failing AND inside =IF(...) -> "Hold"
    shell.select_sheet_cell(3, 2); // D3
    assert(shell.commit_formula_bar("=IF(AND(A3>100, B3=\"Nominal\"), \"Launch\", \"Hold\")"));
    assert(std::get<std::string>(st.get_cell(3, 2)) == "Hold");

    // 4. NOT inside =IF(...) -> "Safe" (since C3 == 1)
    shell.select_sheet_cell(4, 2); // E3
    assert(shell.commit_formula_bar("=IF(NOT(C3=1), \"Armed\", \"Safe\")"));
    assert(std::get<std::string>(st.get_cell(4, 2)) == "Safe");

    // 5. Standalone =OR(A3>100, C3=1) -> "TRUE"
    shell.select_sheet_cell(4, 1); // E2
    assert(shell.commit_formula_bar("=OR(A3>100, C3=1)"));
    assert(std::get<std::string>(st.get_cell(4, 1)) == "TRUE");

    std::cout << "BriansOfficeSuite v2.38.0: BriansSheets AND / OR / NOT Boolean Combinators verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
