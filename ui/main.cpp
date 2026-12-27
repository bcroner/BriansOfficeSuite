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

    // 1. Seed matching "Hyperion" records across all four apps: Word, Sheets, Slides, & Mail
    bos::word::WordDocument word_doc("Project Hyperion flight readiness review.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;
    mail_store.add_message(bos::mail::MailMessage{.id = "201", .from = "flight@triados.org", .to = "brian@triados.org", .subject = "Hyperion Telemetry", .body_plain = "Nominal chamber pressure."});

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const size_t s2 = shell.add_sheet_tab("Telemetry");
    assert(s2 == 1);
    shell.select_sheet_cell(1, 2); // B3 on Telemetry
    assert(shell.commit_formula_bar("Hyperion Stage 1"));

    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Overview", "Suite summary");
    shell.add_new_slide("Hyperion Propulsion", "Methalox stage details");

    // 2. Execute Unified Global Search ("Hyperion") from BriansWord -> expects 4 hits across all 4 apps
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    shell.open_global_search("Hyperion");
    assert(shell.is_global_search_open());

    const auto& hits = shell.global_search_results();
    assert(hits.size() == 4);
    assert(hits[0].app_badge == "WORD");
    assert(hits[1].app_badge == "SHEETS" && hits[1].location == "Telemetry!B3");
    assert(hits[2].app_badge == "SLIDES");
    assert(hits[3].app_badge == "MAIL");

    // Verify TriadOS framebuffer draws the Global Search overlay card (0xFF0F172A) at (230, 130)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[130 * fb.width() + 230] == 0xFF0F172AU);

    // 3. Jump directly to the SHEETS hit -> switches app to Sheets, tab to Telemetry, & cell to B3
    shell.jump_to_global_hit(hits[1]);
    assert(!shell.is_global_search_open());
    assert(shell.active_app() == bos::ui::ActiveApp::Sheets);
    assert(shell.workbook().active_index() == 1);
    assert(shell.selected_cell_label() == "B3");

    std::cout << "BriansOfficeSuite v2.22.0: Unified Global Search (Cmd+Shift+F) Across All Four Apps verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
