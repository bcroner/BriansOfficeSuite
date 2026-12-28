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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.92.0 Mail Priority Auto-Tagging Rules");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "URGENT: Pad 39A Wind Shear Alert", .body_plain = "Upper-level wind profile updated."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "ops@triados.org", .to = "brian@triados.org",
        .subject = "Weekly Cafeteria Menu", .body_plain = "FYI lunch schedule for next week."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "propulsion@triados.org", .to = "brian@triados.org",
        .subject = "Raptor Chamber Check", .body_plain = "Nominal test stand data."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    using Prio = bos::ui::WorkspaceShell::MailPriority;

    // 1. Register custom & standard auto-tagging rules
    shell.add_mail_auto_priority_rule("URGENT", Prio::High);
    shell.add_mail_auto_priority_rule("FYI", Prio::Low);

    const size_t tagged = shell.apply_mail_auto_priority_rules();
    assert(tagged == 2);
    assert(shell.mail_priority(0) == Prio::High);
    assert(shell.mail_priority(1) == Prio::Low);
    assert(shell.mail_priority(2) == Prio::Normal);

    std::cout << "BriansOfficeSuite v2.92.0: BriansMail Priority Auto-Tagging Rules verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
