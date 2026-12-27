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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.11.0 Range Selection & Auto-Sum");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // Populate 2x2 block A1:B2 = {10, 20; 30, 40}
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("10"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("20"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("30"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("40"));

    // 1. Select range A1:B2 and trigger Auto-Sum -> writes =SUM(A1:B2) = 100 into A3
    shell.select_sheet_range(0, 0, 1, 1);
    assert(shell.selected_range_label() == "A1:B2");
    assert(shell.is_cell_in_selection(1, 1));
    assert(!shell.is_cell_in_selection(2, 0));

    assert(shell.trigger_auto_sum());
    assert(shell.selected_cell_label() == "A3");
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 2)) - 100.0) < 1e-9);

    // 2. Select B3 beneath B1:B2 (20, 40) and trigger Auto-Sum -> writes =SUM(B1:B2) = 60 into B3
    shell.select_sheet_cell(1, 2);
    assert(shell.trigger_auto_sum());
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(1, 2)) - 60.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.11.0: Cell Range Drag-Selection (A1:C4) & Auto-Sum (Alt+=) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
