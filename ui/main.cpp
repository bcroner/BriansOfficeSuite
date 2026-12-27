#include <cassert>
#include <cmath>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.21.0 Slide Transitions");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    // 1. Add 3 slides with distinct transition effects (Fade, SlideLeft, Zoom)
    shell.add_new_slide("Slide 1: Title", "Overview");
    shell.add_new_slide("Slide 2: Architecture", "Zero-copy IPC");
    shell.add_new_slide("Slide 3: Benchmarks", "SIMD speedups");

    shell.set_slide_transition(0, bos::slides::TransitionEffect::Fade, 400);
    shell.set_slide_transition(1, bos::slides::TransitionEffect::SlideLeft, 400);
    shell.set_slide_transition(2, bos::slides::TransitionEffect::Zoom, 400);

    // 2. Trigger SlideLeft transition on Slide 1 and verify smoothstep midpoint & completion
    shell.select_slide_with_transition(1);
    assert(shell.slide_animator().is_animating());
    assert(shell.slide_animator().compute_offset_x(1200) == 1200);

    shell.advance_slide_animation_ms(200); // Halfway (smoothstep(0.5) == 0.5)
    assert(shell.slide_animator().compute_offset_x(1200) == 600);

    shell.advance_slide_animation_ms(200); // Complete (400 ms)
    assert(!shell.slide_animator().is_animating());
    assert(shell.slide_animator().compute_offset_x(1200) == 0);

    // 3. Start Auto-Advance Rehearsal Mode (2000 ms per slide) from Slide 0
    shell.select_slide(0);
    shell.start_rehearsal_mode(2000);
    assert(shell.is_rehearsal_mode_active());

    assert(shell.tick_rehearsal(2000)); // Auto-advances Slide 0 -> Slide 1
    assert(shell.recorded_rehearsal_ms(0) == 2000);

    assert(shell.tick_rehearsal(2000)); // Auto-advances Slide 1 -> Slide 2 (triggers Zoom)
    assert(std::abs(shell.slide_animator().compute_zoom_scale() - 0.5f) < 1e-5f);
    shell.advance_slide_animation_ms(400);
    assert(std::abs(shell.slide_animator().compute_zoom_scale() - 1.0f) < 1e-5f);

    // Final slide finishes rehearsal cleanly
    assert(!shell.tick_rehearsal(2000));
    assert(!shell.is_rehearsal_mode_active());

    std::cout << "BriansOfficeSuite v2.21.0: BriansSlides Transitions (Fade, SlideLeft, Zoom) & Rehearsal Mode verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
