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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.12.0 Slide Header Font Scale Slider");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Telemetry", "Custom Header Font Scale");

    using Align = bos::ui::WorkspaceShell::SlideTitleAlignment;
    shell.set_slide_title_alignment(Align::Center);

    // 1. Default title scale is 2
    assert(shell.slide_title_scale() == 2);
    const int32_t x_scale2 = shell.slide_title_x_offset("Stage Telemetry");

    // 2. Increase title scale to 3 -> wider glyph footprint shifts centered start X further left
    shell.set_slide_title_scale(3);
    assert(shell.slide_title_scale() == 3);
    const int32_t x_scale3 = shell.slide_title_x_offset("Stage Telemetry");
    assert(x_scale3 < x_scale2);

    // 3. Verify clamping at [1, 4]
    shell.set_slide_title_scale(0);
    assert(shell.slide_title_scale() == 1);
    shell.set_slide_title_scale(9);
    assert(shell.slide_title_scale() == 4);

    // Restore default scale 2
    shell.set_slide_title_scale(2);

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    std::cout << "BriansOfficeSuite v3.12.0: BriansSlides Custom Header Font Scale Slider verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
