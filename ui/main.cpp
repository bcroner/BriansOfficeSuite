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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.55.0 Slide Background & Gradients");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    shell.add_new_slide("Flight Readiness", "Propulsion & Guidance");

    // 1. Solid custom background color override (0xFF3B0764)
    shell.set_slide_background_color(0xFF3B0764U);
    const auto solid_bg = shell.slide_background_style();
    assert(solid_bg.has_override);
    assert(solid_bg.gradient == bos::ui::WorkspaceShell::SlideGradientPreset::None);
    assert(solid_bg.top_argb == 0xFF3B0764U);

    auto& fb1 = shell.render_triados_frame();
    assert(fb1.data()[140 * fb1.width() + 100] == 0xFF3B0764U);

    // 2. Gradient Preset (SunsetHorizon: top 0xFF7C2D12 -> bottom 0xFF1E1B4B)
    shell.set_slide_gradient_preset(bos::ui::WorkspaceShell::SlideGradientPreset::SunsetHorizon);
    const auto grad_bg = shell.slide_background_style();
    assert(grad_bg.gradient == bos::ui::WorkspaceShell::SlideGradientPreset::SunsetHorizon);
    assert(grad_bg.top_argb == 0xFF7C2D12U);
    assert(grad_bg.bottom_argb == 0xFF1E1B4BU);

    auto& fb2 = shell.render_triados_frame();
    assert(fb2.data()[112 * fb2.width() + 100] == 0xFF7C2D12U);

    // 3. Duplicating slide preserves background override, and Reset BG clears it
    assert(shell.duplicate_active_slide());
    assert(shell.slide_background_style().gradient == bos::ui::WorkspaceShell::SlideGradientPreset::SunsetHorizon);
    shell.clear_slide_background_override();
    assert(!shell.slide_background_style().has_override);

    std::cout << "BriansOfficeSuite v2.55.0: BriansSlides Background Color Picker & Gradient Presets verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
