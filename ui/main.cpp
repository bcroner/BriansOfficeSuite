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

    bos::word::WordDocument word_doc("BriansTriadOS + macOS + Linux Unified Suite");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});

    // Verify TriadOS native ARGB8888 framebuffer rendering of Slides + Mermaid vectors
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("TriadOS Compositor Test", "graph TD; Kernel[TriadOS] --> Shell[WorkspaceShell];");

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 1280 && fb.height() == 800);

    // Active Slides tab (index 2 -> x = 2 * 140 + 16 = 296, y = 16) should be highlighted 0xFF2A76F6
    const uint32_t tab_pixel = fb.data()[16 * fb.width() + 296];
    assert(tab_pixel == 0xFF2A76F6U);

    // First Mermaid node at origin (60, 180) -> interior pixel (80, 200) should be node fill 0xFF1A2C44
    const uint32_t node_pixel = fb.data()[200 * fb.width() + 80];
    assert(node_pixel == 0xFF1A2C44U);

    std::cout << "BriansOfficeSuite v1.3.0: Unified TriadOS, macOS, and Linux Window Backend verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
