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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.95.0 Mail Sender Domain Filter");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Pad 39A Weather Go", .body_plain = "Upper winds within limits."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "vendor@orbitalparts.com", .to = "brian@triados.org",
        .subject = "Cryo Valve Shipment", .body_plain = "Tracking number enclosed."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "propulsion@triados.org", .to = "brian@triados.org",
        .subject = "Raptor Static Fire", .body_plain = "Full duration burn nominal."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Default unfiltered Inbox lists all 3 messages
    assert(shell.mail_sender_domain_filter().empty());
    assert(shell.filtered_mail_messages().size() == 3);

    // 2. Filter by "TriadOS.org" -> normalizes to "@triados.org" and returns 2 matching messages
    shell.set_mail_sender_domain_filter("TriadOS.org");
    assert(shell.mail_sender_domain_filter() == "@triados.org");
    const auto filtered = shell.filtered_mail_messages();
    assert(filtered.size() == 2);
    assert(filtered[0]->from == "range@triados.org");
    assert(filtered[1]->from == "propulsion@triados.org");

    // 3. Clearing domain filter restores all 3 messages
    shell.clear_mail_sender_domain_filter();
    assert(shell.mail_sender_domain_filter().empty());
    assert(shell.filtered_mail_messages().size() == 3);

    std::cout << "BriansOfficeSuite v2.95.0: BriansMail Message Sender Domain Filter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
