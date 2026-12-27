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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.72.0 Slide Master Watermark");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Propulsion Architecture", "Full-Flow Staged Combustion");

    // 1. Default watermark is empty
    assert(shell.slide_watermark().empty());

    // 2. Set custom Slide Master Watermark / Badge Text
    shell.set_slide_watermark("CONFIDENTIAL - FLIGHT OPS");
    assert(shell.slide_watermark() == "CONFIDENTIAL - FLIGHT OPS");

    // Verify TriadOS framebuffer renders watermark badge fill (0xFF1E293B) at (515, 123)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[123 * fb.width() + 515] == 0xFF1E293BU);

    // 3. Clear watermark restores empty state
    shell.clear_slide_watermark();
    assert(shell.slide_watermark().empty());

    std::cout << "BriansOfficeSuite v2.72.0: BriansSlides Slide Master Watermark / Badge Text verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
