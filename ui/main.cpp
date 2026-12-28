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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.5.0 Slide Subtitle Color Override");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Propulsion Architecture", "Full-Flow Staged Combustion Cycle");

    const uint32_t default_sub = shell.effective_slide_subtitle_color();

    // 1. Apply custom Cyan subtitle color override (0xFF38BDF8)
    shell.set_slide_subtitle_color(0xFF38BDF8U);
    assert(shell.effective_slide_subtitle_color() == 0xFF38BDF8U);

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    // 2. Clear override -> restores default Slide Master body/subtitle color
    shell.clear_slide_subtitle_color();
    assert(shell.effective_slide_subtitle_color() == default_sub);

    std::cout << "BriansOfficeSuite v3.5.0: BriansSlides Slide Subtitle Color Override verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
