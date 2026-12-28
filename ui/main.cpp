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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.79.0 Slide Transition Duration Slider");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Separation", "T+162s Nominal");

    // 1. Default transition duration is 350 ms
    assert(shell.slide_transition_duration_ms() == 350U);

    // 2. Set custom transition duration to 850 ms and verify boundary clamping [50, 5000]
    shell.set_slide_transition_duration_ms(850U);
    assert(shell.slide_transition_duration_ms() == 850U);

    shell.set_slide_transition_duration_ms(10U);
    assert(shell.slide_transition_duration_ms() == 50U);

    shell.set_slide_transition_duration_ms(9000U);
    assert(shell.slide_transition_duration_ms() == 5000U);

    std::cout << "BriansOfficeSuite v2.79.0: BriansSlides Transition Duration Slider verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
