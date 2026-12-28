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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.87.0 Slide Alignment Guides Overlay");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Alignment", "Rule of Thirds & Center Guides");

    // 1. Default alignment guides visibility is false
    assert(!shell.slide_grid_guides_visible());

    // 2. Enable Slide Master Grid / Alignment Guides overlay
    shell.set_slide_grid_guides_visible(true);
    assert(shell.slide_grid_guides_visible());

    // Verify TriadOS framebuffer renders vertical center alignment guide (0xFF38BDF8) at x = 400, y = 135
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[135 * fb.width() + 400] == 0xFF38BDF8U);

    // 3. Toggle Alignment Guides off
    shell.set_slide_grid_guides_visible(false);
    assert(!shell.slide_grid_guides_visible());

    std::cout << "BriansOfficeSuite v2.87.0: BriansSlides Grid / Alignment Guides Overlay verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
