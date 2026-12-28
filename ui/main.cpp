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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.97.0 Slide Border / Frame Toggle");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Telemetry", "Custom Slide Border Frame");

    // 1. Default slide frame visibility is true -> top stage border drawn at (60, 129) in accent color
    assert(shell.slide_frame_visible());
    auto& fb_on = shell.render_triados_frame();
    assert(fb_on.data()[129 * fb_on.width() + 60] == 0xFF38BDF8U);

    // 2. Toggle slide frame off -> border pixels cleared
    shell.set_slide_frame_visible(false);
    assert(!shell.slide_frame_visible());
    auto& fb_off = shell.render_triados_frame();
    assert(fb_off.data()[129 * fb_off.width() + 60] != 0xFF38BDF8U);

    // 3. Toggle slide frame back on
    shell.set_slide_frame_visible(true);
    assert(shell.slide_frame_visible());

    std::cout << "BriansOfficeSuite v2.97.0: BriansSlides Slide Border / Frame Toggle verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
