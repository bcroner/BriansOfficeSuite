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

    bos::word::WordDocument word_doc("Clipboard Target: ");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Set Sheet2!A1 = 10, then Sheet1!A1 = "=Sheet2!A1 * 2" -> 20
    const size_t s2 = shell.add_sheet_tab("Sheet2");
    assert(s2 == 1);
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("10"));

    assert(shell.select_sheet_tab(0));
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("=Sheet2!A1 * 2"));
    assert(std::abs(std::get<double>(shell.workbook().sheets()[0].store.get_cell(0, 0)) - 20.0) < 1e-9);

    // 2. Mutate Sheet2!A1 = 50 -> verify Sheet1!A1 automatically cascades to 100
    assert(shell.select_sheet_tab(1));
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("50"));
    assert(std::abs(std::get<double>(shell.workbook().sheets()[0].store.get_cell(0, 0)) - 100.0) < 1e-9);

    // 3. Copy Sheet1!A1 formula ("=Sheet2!A1 * 2") to Clipboard and paste into BriansWord
    assert(shell.select_sheet_tab(0));
    shell.select_sheet_cell(0, 0);
    assert(shell.copy_active_selection_to_clipboard());

    shell.switch_workspace(bos::ui::ActiveApp::Word);
    // Move caret to end of "Clipboard Target: " (18 chars) and paste
    for (int i = 0; i < 18; ++i) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CursorRight, 0, 0, 0, 0, 0, 0});
    }
    assert(shell.paste_clipboard_into_active());
    assert(word_doc.buffer().str() == "Clipboard Target: =Sheet2!A1 * 2");

    std::cout << "BriansOfficeSuite v2.3.0: Cross-Sheet Recalculation Cascade & IPC Clipboard verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
