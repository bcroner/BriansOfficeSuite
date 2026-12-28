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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.90.0 Slide Master Title Alignment");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Telemetry", "Nominal Flight Profile");

    using Align = bos::ui::WorkspaceShell::SlideTitleAlignment;

    // 1. Default title alignment is Left (x = 60 + 16 = 76)
    assert(shell.slide_title_alignment() == Align::Left);
    const int32_t x_left = shell.slide_title_x_offset("Stage Telemetry");
    assert(x_left == 76);

    // 2. Center alignment places title horizontally centered inside stage bounds
    shell.set_slide_title_alignment(Align::Center);
    assert(shell.slide_title_alignment() == Align::Center);
    const int32_t x_center = shell.slide_title_x_offset("Stage Telemetry");
    assert(x_center > x_left);

    // 3. Right alignment places title flush-right inside stage bounds
    shell.set_slide_title_alignment(Align::Right);
    assert(shell.slide_title_alignment() == Align::Right);
    const int32_t x_right = shell.slide_title_x_offset("Stage Telemetry");
    assert(x_right > x_center);

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    std::cout << "BriansOfficeSuite v2.90.0: BriansSlides Slide Master Title Alignment verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
