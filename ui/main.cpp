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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.18.0 Presenter View");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    // 1. Add two slides and attach distinct speaker notes to each slide
    shell.add_new_slide("Mission Overview", "Zero-telemetry C++20 office architecture");
    shell.select_slide(0);
    shell.set_active_slide_notes("Emphasize 60 FPS GPU rendering and IGDC storage.");
    assert(shell.active_slide_notes() == "Emphasize 60 FPS GPU rendering and IGDC storage.");

    shell.add_new_slide("Propulsion Architecture", "SIMD formulas & BriansDB live queries");
    shell.select_slide(1);
    shell.set_active_slide_notes("Demo live =SQL(...) table refresh on Slide 2.");
    assert(shell.active_slide_notes() == "Demo live =SQL(...) table refresh on Slide 2.");

    // Switch back to Slide 0 and confirm its speaker notes are preserved
    shell.select_slide(0);
    assert(shell.active_slide_notes() == "Emphasize 60 FPS GPU rendering and IGDC storage.");

    // 2. Enable Presenter View & verify Presenter Timer (02:05 after 125 seconds)
    shell.set_presenter_view(true);
    assert(shell.is_presenter_view_open());
    shell.start_presenter_timer();
    shell.advance_presenter_timer_seconds(125);
    shell.pause_presenter_timer();
    assert(shell.formatted_presenter_clock() == "02:05");

    // 3. Render TriadOS framebuffer and verify purple Presenter Notes panel (0xFF311042)
    auto& fb = shell.render_triados_frame();
    const int32_t py = static_cast<int32_t>(fb.height()) - 150;
    assert(fb.data()[py * fb.width() + 40] == 0xFF311042U);

    shell.reset_presenter_timer();
    assert(shell.formatted_presenter_clock() == "00:00");

    std::cout << "BriansOfficeSuite v2.18.0: BriansSlides Speaker Notes & Presenter Timer View verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
