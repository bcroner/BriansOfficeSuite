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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.75.0 Slide Aspect Ratio 16:9 vs 4:3");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Launch Trajectory", "Widescreen & Classic Stage");

    using Aspect = bos::ui::WorkspaceShell::SlideAspectRatio;

    // 1. Default aspect ratio is 16:9 Widescreen (680 x 382 at x=60, y=129)
    assert(shell.slide_aspect_ratio() == Aspect::Widescreen16x9);
    const auto r16x9 = shell.slide_stage_bounds();
    assert(r16x9.w == 680 && r16x9.h == 382);

    // 2. Switch to 4:3 Classic (554 x 416 at x=123, y=112)
    shell.set_slide_aspect_ratio(Aspect::Classic4x3);
    assert(shell.slide_aspect_ratio() == Aspect::Classic4x3);
    const auto r4x3 = shell.slide_stage_bounds();
    assert(r4x3.x == 123 && r4x3.w == 554 && r4x3.h == 416);

    // Verify TriadOS framebuffer draws the 4:3 stage top border (0xFF475569) at (200, 112)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[112 * fb.width() + 200] == 0xFF475569U);

    // 3. Switch back to 16:9 Widescreen
    shell.set_slide_aspect_ratio(Aspect::Widescreen16x9);
    assert(shell.slide_aspect_ratio() == Aspect::Widescreen16x9);

    std::cout << "BriansOfficeSuite v2.75.0: BriansSlides Aspect Ratio Switcher (16:9 vs 4:3) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
