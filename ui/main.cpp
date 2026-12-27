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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.52.0 CORREL/SLOPE & Slide Layouts");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify CORREL & SLOPE linear regression in BriansSheets (y = 2x + 10)
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Throttle_X"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Thrust_Y"));

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("1"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("12"));

    shell.select_sheet_cell(0, 2); assert(shell.commit_formula_bar("2"));
    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("14"));

    shell.select_sheet_cell(0, 3); assert(shell.commit_formula_bar("3"));
    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("16"));

    shell.select_sheet_cell(0, 4); assert(shell.commit_formula_bar("4"));
    shell.select_sheet_cell(1, 4); assert(shell.commit_formula_bar("18"));

    const auto& st = shell.workbook().active_sheet().store;

    // =SLOPE(B2:B5, A2:A5) -> 2.0
    shell.select_sheet_cell(2, 1); // C2
    assert(shell.commit_formula_bar("=SLOPE(B2:B5, A2:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 2.0) < 1e-9);

    // =CORREL(B2:B5, A2:A5) -> 1.0
    shell.select_sheet_cell(2, 2); // C3
    assert(shell.commit_formula_bar("=CORREL(B2:B5, A2:A5)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 2)) - 1.0) < 1e-9);

    // 2. Verify BriansSlides Slide Layout Templates (Title, TwoColumn, FullChart)
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Propulsion Trade Study", "");
    assert(shell.apply_slide_layout_template(
        bos::ui::WorkspaceShell::SlideLayoutKind::TwoColumn,
        "Methalox Full-Flow Staged Combustion",
        "ISP 380s | Chamber 350 bar"));
    assert(shell.slide_layout_template() == bos::ui::WorkspaceShell::SlideLayoutKind::TwoColumn);
    assert(deck.slides()[0].elements.size() == 2);

    auto& fb = shell.render_triados_frame();
    assert(fb.data()[200 * fb.width() + 398] == 0xFF38BDF8U);

    assert(shell.apply_slide_layout_template(
        bos::ui::WorkspaceShell::SlideLayoutKind::FullChart,
        "Chamber Pressure Curve"));
    assert(shell.slide_layout_template() == bos::ui::WorkspaceShell::SlideLayoutKind::FullChart);
    assert(deck.slides()[0].elements[0].kind == bos::slides::ElementKind::MermaidDiagram);

    std::cout << "BriansOfficeSuite v2.52.0: CORREL/SLOPE Regression & Slide Layout Templates verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
