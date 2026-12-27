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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.36.0 Mail Folders & Stars");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    // Seed 2 incoming messages + 1 outgoing sent message
    mail_store.add_message(bos::mail::MailMessage{
        .from = "flight@triados.org", .to = "brian@triados.org",
        .subject = "Range Clearance", .body_plain = "Weather green at T-0."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "avionics@triados.org", .to = "brian@triados.org",
        .subject = "Avionics Sign-Off", .body_plain = "IMU calibration nominal."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "brian@triados.org", .to = "director@triados.org",
        .subject = "Go For Launch", .body_plain = "All stations report GO."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Default Inbox folder -> 2 received messages
    assert(shell.mail_folder() == bos::ui::WorkspaceShell::MailFolder::Inbox);
    assert(shell.filtered_mail_messages().size() == 2);

    // 2. Sent folder -> 1 outgoing message ("Go For Launch")
    shell.set_mail_folder(bos::ui::WorkspaceShell::MailFolder::Sent);
    const auto sent_msgs = shell.filtered_mail_messages();
    assert(sent_msgs.size() == 1);
    assert(sent_msgs[0]->subject == "Go For Launch");

    // 3. Star message index 1 ("Avionics Sign-Off") -> Starred folder returns 1 message
    shell.set_mail_starred(1, true);
    assert(shell.is_mail_starred(1));
    shell.set_mail_folder(bos::ui::WorkspaceShell::MailFolder::Starred);
    const auto starred_msgs = shell.filtered_mail_messages();
    assert(starred_msgs.size() == 1);
    assert(starred_msgs[0]->subject == "Avionics Sign-Off");

    // Toggle star off -> Starred folder becomes empty
    shell.toggle_mail_starred(1);
    assert(!shell.is_mail_starred(1));
    assert(shell.filtered_mail_messages().empty());

    std::cout << "BriansOfficeSuite v2.36.0: BriansMail Starred Messages & Folder Filter (Inbox, Starred, Sent) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
