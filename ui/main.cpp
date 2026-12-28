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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.93.0 Slide Progress Bar Toggle");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    shell.add_new_slide("Slide 1", "Liftoff");
    shell.add_new_slide("Slide 2", "Max-Q");
    shell.add_new_slide("Slide 3", "SECO-1");

    // 1. Default progress bar visibility is true; on slide 1 of 3 fraction is 1/3
    assert(shell.slide_progress_bar_visible());
    assert(std::abs(shell.slide_progress_fraction() - (1.0f / 3.0f)) < 1e-5f);

    // 2. Verify TriadOS framebuffer renders accent progress bar at bottom of stage (y = 507, x = 64)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[507 * fb.width() + 64] == 0xFF38BDF8U);

    // 3. Toggle progress bar off and back on
    shell.set_slide_progress_bar_visible(false);
    assert(!shell.slide_progress_bar_visible());
    shell.set_slide_progress_bar_visible(true);
    assert(shell.slide_progress_bar_visible());

    std::cout << "BriansOfficeSuite v2.93.0: BriansSlides Slide Progress Bar Toggle verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
