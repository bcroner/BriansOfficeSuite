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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.63.0 Slide Footer & Slide Numbers");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    shell.add_new_slide("Mission Overview", "Stage 1 & Stage 2");
    shell.add_new_slide("Telemetry Summary", "Nominal Orbit");

    // 1. Configure Slide Master Footer Text & verify Slide Number visibility defaults to true
    assert(shell.slide_numbers_visible());
    shell.set_slide_footer_text("TriadOS Flight Ops");
    assert(shell.slide_footer_text() == "TriadOS Flight Ops");

    // 2. Render TriadOS framebuffer & toggle slide numbers off/on
    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    shell.set_slide_numbers_visible(false);
    assert(!shell.slide_numbers_visible());
    shell.set_slide_numbers_visible(true);
    assert(shell.slide_numbers_visible());

    std::cout << "BriansOfficeSuite v2.63.0: Slide Master Footer Text & Slide Number Toggle verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
