#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.0.0 Milestone");
    bos::sheets::ColumnStore sheet;
    sheet.set_string(0, 0, "Q1"); sheet.set_number(1, 0, 25.0);
    sheet.set_string(0, 1, "Q2"); sheet.set_number(1, 1, 50.0);
    sheet.set_string(0, 2, "Q3"); sheet.set_number(1, 2, 100.0);

    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify Interactive Slide Drag-and-Drop & Element Inspector
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Drag & Drop Architecture", "graph TD; A[Kernel] --> B[Shell];");
    // Mermaid element starts at (60, 180)
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerClick, 0, 90, 210, 0});
    assert(shell.selected_slide_element().has_value() && *shell.selected_slide_element() == 0);
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerMove, 0, 240, 310, 0});
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerUp, 0, 240, 310, 0});
    assert(std::abs(deck.slides()[0].elements[0].position.x - 210.0f) < 1e-3f);
    assert(std::abs(deck.slides()[0].elements[0].position.y - 280.0f) < 1e-3f);

    // 2. Verify Native .bos Save / Open Dialog Round-Trip
    const auto tmp_bos = std::filesystem::temp_directory_path() / "v2_roundtrip.bos";
    std::filesystem::remove(tmp_bos);
    assert(shell.save_workspace_bos(tmp_bos.string()));
    deck.add_slide("Temporary Extra Slide");
    assert(deck.slides().size() == 2);
    assert(shell.open_workspace_bos(tmp_bos.string()));
    assert(deck.slides().size() == 1);
    std::filesystem::remove(tmp_bos);

    // 3. Verify Live BriansSheets Chart & Sparkline Renderer in TriadOS Framebuffer
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.set_active_sheet_chart({
        "Quarterly Velocity",
        bos::sheets::ChartKind::Bar,
        0, 1, 0, 2,
        28.0f, 400.0f, 620.0f, 240.0f
    });
    auto pts = shell.compute_active_chart_points();
    assert(pts.size() == 3 && std::abs(pts[2].norm_y - 1.0f) < 1e-5f);

    auto& fb = shell.render_triados_frame();
    size_t emerald_bar_pixels = 0;
    for (uint32_t y = 434; y < 600; ++y) {
        for (uint32_t x = 52; x < 620; ++x) {
            if (fb.data()[y * fb.width() + x] == 0xFF10B981U) ++emerald_bar_pixels;
        }
    }
    assert(emerald_bar_pixels > 200);

    std::cout << "BriansOfficeSuite v2.0.0: Slide Drag-and-Drop, .bos Save/Open Dialogs, & Sheet Charts verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
