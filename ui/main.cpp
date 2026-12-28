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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.82.0 Mail Thread Grouping");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "LOX Chilldown Status", .body_plain = "Chilldown started at T-40m."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "propulsion@triados.org", .to = "brian@triados.org",
        .subject = "Re: LOX Chilldown Status", .body_plain = "Manifold temp nominal."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "guidance@triados.org", .to = "brian@triados.org",
        .subject = "IMU Alignment Complete", .body_plain = "Nav solution locked."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Default flat view lists all 3 Inbox messages; thread count for "LOX Chilldown Status" is 2
    assert(!shell.mail_thread_grouping());
    assert(shell.filtered_mail_messages().size() == 3);
    assert(shell.mail_thread_count_for_subject("Re: LOX Chilldown Status") == 2);

    // 2. Enabling Thread Grouping collapses the 2 "LOX Chilldown Status" messages into 1 thread -> 2 rows total
    shell.set_mail_thread_grouping(true);
    assert(shell.mail_thread_grouping());
    const auto grouped = shell.filtered_mail_messages();
    assert(grouped.size() == 2);
    assert(grouped[0]->subject == "LOX Chilldown Status");
    assert(grouped[1]->subject == "IMU Alignment Complete");

    // 3. Disabling Thread Grouping restores all 3 individual messages
    shell.set_mail_thread_grouping(false);
    assert(shell.filtered_mail_messages().size() == 3);

    std::cout << "BriansOfficeSuite v2.82.0: BriansMail Thread Grouping / Conversation View verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
