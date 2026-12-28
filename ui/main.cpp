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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.16.0 Slide Background Grid Spacing");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Stage Alignment", "Custom Background Grid Spacing");

    // 1. Default grid spacing is 40 px; verify [16, 160] clamping
    assert(shell.slide_grid_spacing_px() == 40);
    shell.set_slide_grid_spacing_px(8);
    assert(shell.slide_grid_spacing_px() == 16);
    shell.set_slide_grid_spacing_px(300);
    assert(shell.slide_grid_spacing_px() == 160);

    // 2. Set grid spacing to 32 px and enable Alignment Guides -> vertical grid line at x = 60 + 32 = 92
    shell.set_slide_grid_spacing_px(32);
    assert(shell.slide_grid_spacing_px() == 32);
    shell.set_slide_grid_guides_visible(true);

    auto& fb = shell.render_triados_frame();
    assert(fb.data()[135 * fb.width() + 92] == 0xFF334155U);

    shell.set_slide_grid_guides_visible(false);

    std::cout << "BriansOfficeSuite v3.16.0: BriansSlides Custom Background Grid Spacing verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
