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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.67.0 Slide Grid Overview Mode");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    shell.add_new_slide("Launch Readiness", "T-0 Checklist");
    shell.add_new_slide("Stage Separation", "T+162s Nominal");
    shell.add_new_slide("Orbital Insertion", "SECO-1 Confirmed");

    // 1. Enable Slide Grid Overview / Thumbnail Strip mode
    assert(!shell.slide_overview_mode());
    shell.set_slide_overview_mode(true);
    assert(shell.slide_overview_mode());

    // 2. Verify TriadOS framebuffer renders active thumbnail border (0xFF38BDF8) at (73, 161)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[161 * fb.width() + 73] == 0xFF38BDF8U);

    // 3. Toggle Slide Grid Overview off to return to single-slide stage
    shell.set_slide_overview_mode(false);
    assert(!shell.slide_overview_mode());

    std::cout << "BriansOfficeSuite v2.67.0: BriansSlides Slide Grid Overview / Thumbnail Strip Mode verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
