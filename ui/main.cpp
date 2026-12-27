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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.24.0 Slide Master Themes");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Launch Vehicle Schematics", "Stage 1 & Stage 2 propellant tanks");

    // 1. Verify default Dark Nebula theme
    assert(shell.slide_master_theme() == bos::slides::SlideThemeKind::DarkNebula);
    assert(shell.slide_master_palette().canvas_bg_argb == 0xFF0F172AU);
    assert(!shell.slide_master_palette().draw_blueprint_grid);

    // 2. Switch to Solarized Light -> warm cream canvas (0xFFFDF6E3) & dark ink (0xFF073642)
    shell.set_slide_master_theme(bos::slides::SlideThemeKind::SolarizedLight);
    assert(shell.slide_master_palette().name == "Solarized Light");
    assert(shell.slide_master_palette().canvas_bg_argb == 0xFFFDF6E3U);
    assert(shell.slide_master_palette().title_text_argb == 0xFF073642U);

    auto& fb_solar = shell.render_triados_frame();
    assert(fb_solar.data()[200 * fb_solar.width() + 100] == 0xFFFDF6E3U);

    // 3. Switch to Blueprint -> cobalt CAD canvas (0xFF0A2540) with drafting grid enabled
    shell.set_slide_master_theme(bos::slides::SlideThemeKind::Blueprint);
    assert(shell.slide_master_palette().name == "Blueprint");
    assert(shell.slide_master_palette().draw_blueprint_grid);

    auto& fb_bp = shell.render_triados_frame();
    assert(fb_bp.data()[200 * fb_bp.width() + 105] == 0xFF0A2540U);

    std::cout << "BriansOfficeSuite v2.24.0: Slide Master Themes (Dark Nebula, Solarized Light, Blueprint) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
