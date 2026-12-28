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

    const std::string doc_md =
        "# Flight Manual\n"
        "## Propulsion\n"
        "### Chamber Pressure\n"
        "```cpp\n"
        "# Not a heading inside code\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Table of Contents Generator (insert_word_toc()) & Undo support
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    assert(shell.insert_word_toc());
    const std::string with_toc = word_doc.buffer().str();
    assert(with_toc.starts_with(
        "## Table of Contents\n"
        "- [Flight Manual](#flight-manual)\n"
        "  - [Propulsion](#propulsion)\n"
        "    - [Chamber Pressure](#chamber-pressure)\n\n"
    ));
    assert(with_toc.find("Not a heading inside code](#") == std::string::npos);

    // Undo cleanly removes inserted Table of Contents
    assert(word_doc.history().undo());
    assert(word_doc.buffer().str() == doc_md);

    // 2. Verify BriansSheets EVEN, ODD, & SIGN
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=EVEN(3.2)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 4.0) < 1e-9);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=EVEN(-3.2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - (-4.0)) < 1e-9);

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=ODD(2.1)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 3.0) < 1e-9);

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=SIGN(-42)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - (-1.0)) < 1e-9);

    shell.select_sheet_cell(4, 0); assert(shell.commit_formula_bar("=SIGN(0)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - 0.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.77.0: Word Table of Contents Generator & EVEN/ODD/SIGN verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
