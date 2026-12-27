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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.60.0 Slide Master Typography & Accent");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Orbital Telemetry Overview", "Stage 1 & Stage 2 Separation");

    // 1. Default typography has title_font_scale == 2, body_font_scale == 1, accent == 0xFF38BDF8
    const auto def_typo = shell.slide_master_typography();
    assert(def_typo.title_font_scale == 2);
    assert(def_typo.body_font_scale == 1);
    assert(def_typo.accent_argb == 0xFF38BDF8U);

    // 2. Customize Title/Body font scales and set Emerald Accent Color (0xFF10B981)
    shell.set_slide_master_font_scales(3, 2);
    shell.set_slide_master_accent_color(0xFF10B981U);

    const auto custom_typo = shell.slide_master_typography();
    assert(custom_typo.title_font_scale == 3);
    assert(custom_typo.body_font_scale == 2);
    assert(custom_typo.accent_argb == 0xFF10B981U);

    // Verify TriadOS framebuffer renders custom Emerald accent rule at y = 149, x = 100
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[149 * fb.width() + 100] == 0xFF10B981U);

    // 3. Reset restores default typography and accent color
    shell.reset_slide_master_typography();
    assert(shell.slide_master_typography().accent_argb == 0xFF38BDF8U);

    std::cout << "BriansOfficeSuite v2.60.0: Slide Master Font Size & Accent Color Customization verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
