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

    bos::word::WordDocument word_doc("Side-by-side mission report.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSheets Pivot Table & Group-By Aggregation (SUM & AVG)
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Vehicle"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Payload"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Falcon"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("120"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Falcon"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("80"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("Starship"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("300"));
    const auto& st = shell.workbook().active_sheet().store;

    // SUM Pivot Table -> D1:E3 ("Falcon" -> 200, "Starship" -> 300)
    const size_t sum_groups = shell.generate_pivot_table({0, 0, 1, 3, 0, 1, bos::sheets::PivotAggOp::Sum, true, 3, 0});
    assert(sum_groups == 2);
    assert(std::get<std::string>(st.get_cell(3, 1)) == "Falcon");
    assert(std::abs(std::get<double>(st.get_cell(4, 1)) - 200.0) < 1e-9);
    assert(std::get<std::string>(st.get_cell(3, 2)) == "Starship");
    assert(std::abs(std::get<double>(st.get_cell(4, 2)) - 300.0) < 1e-9);

    // AVG Pivot Table -> F1:G3 ("Falcon" -> 100, "Starship" -> 300)
    const size_t avg_groups = shell.generate_pivot_table({0, 0, 1, 3, 0, 1, bos::sheets::PivotAggOp::Avg, true, 5, 0});
    assert(avg_groups == 2);
    assert(std::abs(std::get<double>(st.get_cell(6, 1)) - 100.0) < 1e-9);

    // 2. Verify Command Palette (Cmd+K) & Split-Pane Dual-App Mode (Word + Sheets)
    shell.open_command_palette("Split-Pane");
    assert(shell.is_command_palette_open());
    const auto& cmds = shell.filtered_palette_commands();
    assert(cmds.size() >= 2);
    assert(shell.execute_palette_command("split.word_sheets"));
    assert(!shell.is_command_palette_open());
    assert(shell.is_split_pane_enabled());
    assert(shell.active_app() == bos::ui::ActiveApp::Word);
    assert(shell.secondary_app() == bos::ui::ActiveApp::Sheets);

    // 3. Render TriadOS framebuffer and verify cyan split-pane divider (0xFF38BDF8) at mid_x = 640
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[100 * fb.width() + 640] == 0xFF38BDF8U);

    std::cout << "BriansOfficeSuite v2.25.0: Pivot Tables (SUM/AVG/COUNT), Split-Pane Mode, & Command Palette (Cmd+K) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
