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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.40.0 Slide Duplicate & Reorder");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    // 1. Add 2 slides and attach speaker notes to Slide 0
    shell.add_new_slide("Mission Overview", "Launch trajectory");
    shell.add_new_slide("Propulsion", "Stage 1 chamber pressure");
    assert(deck.slides().size() == 2);

    shell.select_slide_with_transition(0);
    shell.set_slide_speaker_notes(0, "Opening briefing notes");

    // 2. Duplicate Slide 0 -> inserts copy at index 1 with matching title & speaker notes
    assert(shell.duplicate_active_slide());
    assert(deck.slides().size() == 3);
    assert(shell.active_slide_index() == 1);
    assert(deck.slides()[1].title == "Mission Overview");
    assert(shell.slide_speaker_notes(1) == "Opening briefing notes");

    // 3. Move active slide (index 1) Down -> swaps with "Propulsion" at index 2
    assert(shell.move_active_slide_down());
    assert(shell.active_slide_index() == 2);
    assert(deck.slides()[1].title == "Propulsion");
    assert(deck.slides()[2].title == "Mission Overview");
    assert(shell.slide_speaker_notes(2) == "Opening briefing notes");

    // 4. Move active slide (index 2) Up -> restores index 1
    assert(shell.move_active_slide_up());
    assert(shell.active_slide_index() == 1);
    assert(deck.slides()[1].title == "Mission Overview");
    assert(deck.slides()[2].title == "Propulsion");

    std::cout << "BriansOfficeSuite v2.40.0: BriansSlides Duplicate Slide & Reorder Up/Down Controls verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
