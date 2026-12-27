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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.54.0 Mail Priority Flags");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "T-0 Weather Hold", .body_plain = "Upper-level wind shear advisory."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "catering@triados.org", .to = "brian@triados.org",
        .subject = "Crew Lunch Menu", .body_plain = "Sandwiches available in hangar B."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    using Priority = bos::ui::WorkspaceShell::MailPriority;
    using Filter = bos::ui::WorkspaceShell::MailPriorityFilter;

    // 1. Default priority is Normal; flag message 0 as High and message 1 as Low
    assert(shell.mail_priority(0) == Priority::Normal);
    shell.set_mail_priority(0, Priority::High);
    shell.set_mail_priority(1, Priority::Low);
    assert(shell.mail_priority(0) == Priority::High);
    assert(shell.mail_priority(1) == Priority::Low);

    // 2. All filter shows both Inbox messages
    assert(shell.filtered_mail_messages().size() == 2);

    // 3. HighOnly priority filter narrows Inbox to only the High-priority message
    shell.set_mail_priority_filter(Filter::HighOnly);
    assert(shell.mail_priority_filter() == Filter::HighOnly);
    const auto high_msgs = shell.filtered_mail_messages();
    assert(high_msgs.size() == 1);
    assert(high_msgs[0]->subject == "T-0 Weather Hold");

    // 4. LowOnly priority filter narrows Inbox to only the Low-priority message
    shell.set_mail_priority_filter(Filter::LowOnly);
    const auto low_msgs = shell.filtered_mail_messages();
    assert(low_msgs.size() == 1);
    assert(low_msgs[0]->subject == "Crew Lunch Menu");

    std::cout << "BriansOfficeSuite v2.54.0: BriansMail Message Priority Flag & Filter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
