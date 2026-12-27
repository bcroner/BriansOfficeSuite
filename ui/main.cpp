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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.9.0 Sheet Keyboard Navigation");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Start at A1 (col 0, row 0), type "120", and press Enter -> commits 120 to A1 & moves to A2 (0, 1)
    shell.select_sheet_cell(0, 0);
    for (char ch : std::string_view("120")) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CharInput, 0, 0, 0, ch, 0, 0});
    }
    shell.handle_triados_event({bos::ui::TriadEventKind::Enter, 0, 0, 0, 0, 0, 0});
    assert(shell.selected_cell_label() == "A2");
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 0)) - 120.0) < 1e-9);

    // 2. Type "=A1 * 2" in A2 and press Enter -> commits 240 to A2 & moves to A3 (0, 2)
    for (char ch : std::string_view("=A1 * 2")) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CharInput, 0, 0, 0, ch, 0, 0});
    }
    shell.handle_triados_event({bos::ui::TriadEventKind::Enter, 0, 0, 0, 0, 0, 0});
    assert(shell.selected_cell_label() == "A3");
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 1)) - 240.0) < 1e-9);

    // 3. Navigate with Arrow keys: Right -> B3, Up -> B2, Left -> A2 (syncs formula bar to "=A1 * 2")
    shell.handle_triados_event({bos::ui::TriadEventKind::CursorRight, 0, 0, 0, 0, 0, 0});
    assert(shell.selected_cell_label() == "B3");
    shell.handle_triados_event({bos::ui::TriadEventKind::CursorUp, 0, 0, 0, 0, 0, 0});
    assert(shell.selected_cell_label() == "B2");
    shell.handle_triados_event({bos::ui::TriadEventKind::CursorLeft, 0, 0, 0, 0, 0, 0});
    assert(shell.selected_cell_label() == "A2");

    std::cout << "BriansOfficeSuite v2.9.0: BriansSheets Arrow-Key Navigation & Enter Commit verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
