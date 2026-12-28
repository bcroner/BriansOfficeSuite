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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.83.0 Speaker Notes Overlay & Predicate Functions");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSlides Speaker Notes Overlay Toggle
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Separation", "T+162s Nominal");
    deck.slides()[0].speaker_notes = "Confirm MVac ignition immediately after MECO.";

    assert(!shell.slide_speaker_notes_visible());
    shell.set_slide_speaker_notes_visible(true);
    assert(shell.slide_speaker_notes_visible());

    auto& fb = shell.render_triados_frame();
    assert(fb.data()[464 * fb.width() + 72] == 0xFF020617U);

    shell.set_slide_speaker_notes_visible(false);
    assert(!shell.slide_speaker_notes_visible());

    // 2. Verify BriansSheets ISODD, ISEVEN, ISBLANK, & ISNUMBER
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("7"));       // A1 = 7
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Falcon"));  // A2 = "Falcon" (A3 stays blank)

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=ISODD(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("=ISEVEN(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 0.0) < 1e-9);

    shell.select_sheet_cell(1, 2); assert(shell.commit_formula_bar("=ISBLANK(A3)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 3); assert(shell.commit_formula_bar("=ISNUMBER(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 3)) - 1.0) < 1e-9);

    shell.select_sheet_cell(1, 4); assert(shell.commit_formula_bar("=ISNUMBER(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 4)) - 0.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.83.0: Speaker Notes Overlay & ISODD/ISEVEN/ISBLANK/ISNUMBER verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
