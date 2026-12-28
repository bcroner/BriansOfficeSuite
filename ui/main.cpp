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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.3.0 Mail Batch Mark-All-As-Read");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Pad 39A Weather Briefing", .body_plain = "Upper-level winds nominal."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "propulsion@triados.org", .to = "brian@triados.org",
        .subject = "Raptor Static Fire Data", .body_plain = "Chamber pressure 350 bar."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "vendor@orbitalparts.com", .to = "brian@triados.org",
        .subject = "Valve Telemetry Log", .body_plain = "Calibration report attached."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. All 3 Inbox messages start unread
    assert(shell.mail_unread_count() == 3);

    // 2. Filter to @triados.org (2 messages) and mark all filtered messages read -> 1 unread remains
    shell.set_mail_sender_domain_filter("@triados.org");
    const size_t marked_triados = shell.mark_all_filtered_mail_read();
    assert(marked_triados == 2);
    assert(!shell.is_mail_unread(0));
    assert(!shell.is_mail_unread(1));
    assert(shell.is_mail_unread(2));
    assert(shell.mail_unread_count() == 1);

    // 3. Clear domain filter and mark remaining message read -> 0 unread
    shell.clear_mail_sender_domain_filter();
    assert(shell.mark_all_filtered_mail_read() == 1);
    assert(shell.mail_unread_count() == 0);

    std::cout << "BriansOfficeSuite v3.3.0: BriansMail Batch Mark-All-As-Read verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
