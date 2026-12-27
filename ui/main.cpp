#include <cassert>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.31.0 Chart to Slide Export");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Populate BriansSheets data & bind Live Bar Chart
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Subsystem"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Mass_kg"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Stage 1"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("1200"));
    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("Stage 2"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("850"));
    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("Fairing"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("320"));

    shell.bind_live_chart("Mass Breakdown (kg)", bos::sheets::LiveChartKind::Bar, 0, 1, 1, 3);
    assert(shell.is_live_chart_enabled());

    // 2. Export Live Chart directly into BriansSlides as a vector SlideElementKind::Chart
    assert(shell.export_live_chart_to_slide(true));
    assert(shell.active_app() == bos::ui::ActiveApp::Slides);
    assert(shell.slide_has_exported_chart(0));
    assert(deck.slides().size() == 1);

    const auto& elements = deck.slides()[0].elements;
    assert(!elements.empty());
    assert(elements.back().kind == bos::slides::SlideElementKind::Chart);
    assert(elements.back().content == "CHART|BAR|Mass Breakdown (kg)|Stage 1:1200,Stage 2:850,Fairing:320");

    // 3. Render TriadOS framebuffer and verify vector chart container (0xFF312E81) at (160, 180)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[180 * fb.width() + 160] == 0xFF312E81U);

    std::cout << "BriansOfficeSuite v2.31.0: Export BriansSheets Live Charts to BriansSlides verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
