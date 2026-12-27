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
        else if (arg.starts_with("-psn_")) launch_gui = true; // macOS LaunchServices Finder/Spotlight flag
    }

    // Automatically launch GUI if invoked from Finder/Spotlight without an interactive TTY
    if (!cli_headless && !launch_gui) {
        const char* term = std::getenv("TERM");
        if (term == nullptr || std::string_view(term) == "dumb") {
            launch_gui = true;
        }
    }

    bos::word::WordDocument word_doc("BriansOfficeSuite v0.9.0 macOS Native App Bundle");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    for (size_t r = 0; r < 5; ++r) {
        shell.select_sheet_cell(0, r);
        assert(shell.commit_formula_bar(std::to_string((r + 1) * 10)));
    }
    shell.select_sheet_cell(0, 5);
    assert(shell.commit_formula_bar("=SUM(A1:A5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 150.0) < 1e-9);

    std::cout << "BriansOfficeSuite v0.9.0: macOS .app bundle & workspace checks passed.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
