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

    const std::string report_text =
        "Booster telemetry nominal. Stage separation confirmed at T+162 seconds!\n\n"
        "Second stage Raptor vacuum engine ignited cleanly. Orbital insertion is on track?";

    bos::word::WordDocument word_doc(report_text);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Verify Paragraph Count (2), Sentence Count (4), Word Count (23), and Reading Time
    const auto stats = shell.word_document_stats();
    assert(stats.paragraph_count == 2);
    assert(stats.sentence_count == 4);
    assert(stats.word_count == 23);
    assert(stats.reading_time_minutes == 1);
    assert(stats.reading_time_seconds >= 6);

    // 2. Render TriadOS framebuffer with Document Statistics HUD strip
    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    std::cout << "BriansOfficeSuite v2.68.0: BriansWord Document Statistics HUD verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
