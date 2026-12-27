#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.4.0 Multi-Sheet .bos Persistence");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Create Sheet2 ("Revenue") with B1 = 250.0 and Sheet1 with A1 = "=Revenue!B1 * 3" -> 750.0
    const size_t rev_idx = shell.add_sheet_tab("Revenue");
    assert(rev_idx == 1);
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("250"));

    assert(shell.select_sheet_tab(0));
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=Revenue!B1 * 3"));
    assert(std::abs(std::get<double>(shell.workbook().sheets()[0].store.get_cell(0, 0)) - 750.0) < 1e-9);

    // 2. Save entire multi-sheet workbook + formulas to IGDC-compressed .bos file
    const auto tmp_wb_bos = std::filesystem::temp_directory_path() / "multi_sheet_workbook.bos";
    std::filesystem::remove(tmp_wb_bos);
    assert(shell.save_workspace_bos(tmp_wb_bos.string()));
    assert(std::filesystem::exists(tmp_wb_bos));

    // 3. Load into a fresh WorkspaceShell and verify all tabs, formulas, and cascade recalculation work
    bos::ui::WorkspaceShell restored_shell;
    restored_shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    restored_shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    assert(restored_shell.open_workspace_bos(tmp_wb_bos.string()));

    assert(restored_shell.workbook().sheet_count() == 2);
    assert(restored_shell.workbook().sheets()[1].name == "Revenue");
    assert(std::abs(std::get<double>(restored_shell.workbook().sheets()[0].store.get_cell(0, 0)) - 750.0) < 1e-9);

    // Mutate Revenue!B1 = 400 in restored workbook -> verify Sheet1!A1 cascades to 1200
    assert(restored_shell.select_sheet_tab(1));
    restored_shell.select_sheet_cell(1, 0);
    assert(restored_shell.commit_formula_bar("400"));
    assert(std::abs(std::get<double>(restored_shell.workbook().sheets()[0].store.get_cell(0, 0)) - 1200.0) < 1e-9);

    std::filesystem::remove(tmp_wb_bos);

    std::cout << "BriansOfficeSuite v2.4.0: Multi-Sheet Workbook .bos IGDC persistence verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
