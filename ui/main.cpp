#include <cassert>
#include <cmath>
#include <iostream>
#include <string_view>
#include <variant>
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    bos::word::WordDocument word_doc("BriansOfficeSuite v0.8.2 Live Workspace");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Enter A1:A5 = {10, 20, 30, 40, 50} via the interactive formula bar
    for (size_t r = 0; r < 5; ++r) {
        shell.select_sheet_cell(0, r);
        assert(shell.commit_formula_bar(std::to_string((r + 1) * 10)));
    }

    // 2. Select A6 (col 0, row 5) and type "=SUM(A1:A5)" -> 150
    shell.select_sheet_cell(0, 5);
    assert(shell.selected_cell_label() == "A6");
    assert(shell.commit_formula_bar("=SUM(A1:A5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 150.0) < 1e-9);

    // 3. Select A7 (col 0, row 6) and type "=AVERAGE(A1:A6)" -> (150 + 150) / 6 = 50
    shell.select_sheet_cell(0, 6);
    assert(shell.selected_cell_label() == "A7");
    assert(shell.commit_formula_bar("=AVERAGE(A1:A6)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 6)) - 50.0) < 1e-9);

    // 4. Edit A1 from "10" to "70" in the formula bar -> A6 becomes 210, A7 becomes 70
    shell.select_sheet_cell(0, 0);
    assert(shell.selected_cell_label() == "A1");
    assert(shell.commit_formula_bar("70"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 210.0) < 1e-9);
    assert(std::abs(std::get<double>(sheet.get_cell(0, 6)) - 70.0) < 1e-9);

    std::cout << "BriansOfficeSuite v0.8.2: Interactive Formula Bar & live DependencyGraph cell editor verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
