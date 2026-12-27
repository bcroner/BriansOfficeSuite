#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.29.0 Live Chart Auto-Sync");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Seed table A1:B4 (Quarter | Thrust_kN)
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Quarter"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Thrust_kN"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Q1"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("100"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Q2"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("200"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("Q3"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("300"));

    // Bind Live Bar Chart to labels A2:A4 and values B2:B4
    shell.bind_live_chart("Stage Thrust", bos::sheets::LiveChartKind::Bar, 0, 1, 1, 3);
    assert(shell.is_live_chart_enabled());
    assert(shell.live_chart().points.size() == 3);
    assert(std::abs(shell.live_chart().max_value - 300.0) < 1e-9);
    const uint64_t gen_before = shell.live_chart().sync_generation;

    // 2. Edit cell B3 ("Q2") from 200 -> 500 -> Live Chart updates automatically!
    shell.select_sheet_cell(1, 2);
    assert(shell.commit_formula_bar("500"));
    assert(shell.live_chart().sync_generation > gen_before);
    assert(std::abs(shell.live_chart().points[1].value - 500.0) < 1e-9);
    assert(std::abs(shell.live_chart().max_value - 500.0) < 1e-9);

    // 3. Switch to Pie Chart -> verify share ratios (100/900, 500/900, 300/900)
    shell.set_live_chart_kind(bos::sheets::LiveChartKind::Pie);
    assert(std::abs(shell.live_chart().total_value - 900.0) < 1e-9);
    assert(std::abs(shell.live_chart().points[1].share_ratio - (500.0 / 900.0)) < 1e-6);

    // 4. Render TriadOS framebuffer and verify Live Chart panel (0xFF0F172A) at (800, 140)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[140 * fb.width() + 800] == 0xFF0F172AU);

    std::cout << "BriansOfficeSuite v2.29.0: Live Chart Data-Range Auto-Sync verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
