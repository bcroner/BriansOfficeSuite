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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.88.0 Mail Read-Time & Word Count Badge");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    const std::string body =
        "Booster stage separation confirmed at T+162 seconds. "
        "Second stage Raptor vacuum engine ignited cleanly.";

    mail_store.add_message(bos::mail::MailMessage{
        .from = "telemetry@triados.org",
        .to = "brian@triados.org",
        .subject = "Stage-2 Burn Telemetry",
        .body_plain = body
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Verify selected_mail_stats() word count (15), char count (105), and reading time
    const auto stats = shell.selected_mail_stats();
    assert(stats.word_count == 15);
    assert(stats.char_count == body.size());
    assert(stats.reading_time_minutes == 1);
    assert(stats.reading_time_seconds >= 4);

    // 2. Render TriadOS framebuffer with MSG WORDS / READ badge
    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    std::cout << "BriansOfficeSuite v2.88.0: BriansMail Read-Time / Word Count Estimate Badge verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
