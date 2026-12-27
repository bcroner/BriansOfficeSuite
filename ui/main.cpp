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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.35.0 TEXTJOIN & CONCAT");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed range A2:A5 with an intentional empty cell at A4
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Stage"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Booster"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Core"));
    // A4 (0, 3) left empty intentionally
    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("Upper"));

    const auto& st = shell.workbook().active_sheet().store;

    // 2. =TEXTJOIN(", ", TRUE, A2:A5) -> "Booster, Core, Upper" (ignores empty A4)
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=TEXTJOIN(\", \", TRUE, A2:A5)"));
    assert(std::get<std::string>(st.get_cell(1, 1)) == "Booster, Core, Upper");

    // 3. =TEXTJOIN("-", FALSE, A2:A5) -> "Booster-Core--Upper" (preserves empty A4)
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=TEXTJOIN(\"-\", FALSE, A2:A5)"));
    assert(std::get<std::string>(st.get_cell(1, 2)) == "Booster-Core--Upper");

    // 4. =CONCAT("Stack: ", A2, " + ", A5) -> "Stack: Booster + Upper"
    shell.select_sheet_cell(1, 3); // B4
    assert(shell.commit_formula_bar("=CONCAT(\"Stack: \", A2, \" + \", A5)"));
    assert(std::get<std::string>(st.get_cell(1, 3)) == "Stack: Booster + Upper");

    std::cout << "BriansOfficeSuite v2.35.0: BriansSheets TEXTJOIN & CONCAT String Formula Functions verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
