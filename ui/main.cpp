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

    bos::word::WordDocument word_doc("Alpha beta Alpha");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Test Find & Replace + Undo in BriansWord
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    shell.open_find_replace(true);
    assert(shell.is_find_replace_open());
    shell.set_find_replace_terms("Alpha", "Omega");
    assert(shell.find_next_match());
    assert(shell.replace_all_matches() == 2);
    assert(word_doc.buffer().str() == "Omega beta Omega");
    assert(shell.word_undo());
    assert(word_doc.buffer().str() == "Omega beta Alpha");

    // 2. Test Cross-Sheet Formula Find & Replace + Recalculation Cascade in BriansSheets
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const size_t data2_idx = shell.add_sheet_tab("Data2");
    assert(data2_idx == 1);
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("40"));

    assert(shell.select_sheet_tab(0));
    shell.select_sheet_cell(0, 0);
    // Initially points to non-existent Sheet2!A1 (evaluates to 0 + 5 = 5)
    assert(shell.commit_formula_bar("=Sheet2!A1 + 5"));
    assert(std::abs(std::get<double>(shell.workbook().sheets()[0].store.get_cell(0, 0)) - 5.0) < 1e-9);

    // Replace "Sheet2" -> "Data2" across workbook -> updates formula to "=Data2!A1 + 5" and recalculates to 45
    shell.set_find_replace_terms("Sheet2", "Data2");
    assert(shell.replace_all_matches() == 1);
    assert(std::abs(std::get<double>(shell.workbook().sheets()[0].store.get_cell(0, 0)) - 45.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.5.0: Find & Replace (Cmd+F / Cmd+H) across Word & Sheets verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
