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

    bos::word::WordDocument word_doc("BriansTriadOS 8x16 Bitmap Font Active");
    bos::sheets::ColumnStore sheet;
    sheet.set_string(0, 0, "Alloy");
    sheet.set_number(1, 0, 8.19);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});

    // Render Slides workspace into TriadOS ARGB8888 framebuffer & verify glyph pixels
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("TriadOS Font Test", "graph TD; A[Kernel] --> B[GUI];");

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 1280 && fb.height() == 800);

    // Count crisp white glyph pixels (0xFFFFFFFF) drawn inside the active Slides ribbon tab ("BriansSlides")
    size_t white_glyph_pixels = 0;
    for (uint32_t y = 14; y < 34; ++y) {
        for (uint32_t x = 300; x < 410; ++x) {
            if (fb.data()[y * fb.width() + x] == 0xFFFFFFFFU) {
                ++white_glyph_pixels;
            }
        }
    }
    assert(white_glyph_pixels > 50);

    std::cout << "BriansOfficeSuite v1.5.0: TriadOS 8x16 Bitmap Font Rasterizer verified ("
              << white_glyph_pixels << " ribbon glyph pixels drawn).\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
