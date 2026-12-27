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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.39.0 Mail Unread Badges");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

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

    using Folder = bos::ui::WorkspaceShell::MailFolder;

    // 1. Incoming messages start unread (Inbox = 2 unread), Sent defaults to read (0 unread)
    assert(shell.is_mail_unread(0));
    assert(shell.is_mail_unread(1));
    assert(!shell.is_mail_unread(2));
    assert(shell.unread_mail_count(Folder::Inbox) == 2);
    assert(shell.unread_mail_count(Folder::Sent) == 0);
    assert(shell.unread_mail_count(Folder::Starred) == 0);

    // 2. Star message 1 -> Starred unread count becomes 1
    shell.set_mail_starred(1, true);
    assert(shell.unread_mail_count(Folder::Starred) == 1);

    // 3. Mark message 0 as read -> Inbox unread count drops to 1
    shell.toggle_mail_unread(0);
    assert(!shell.is_mail_unread(0));
    assert(shell.unread_mail_count(Folder::Inbox) == 1);

    // 4. Mark all read -> all folder unread badges drop to 0
    shell.mark_all_mail_read();
    assert(shell.unread_mail_count(Folder::Inbox) == 0);
    assert(shell.unread_mail_count(Folder::Starred) == 0);

    std::cout << "BriansOfficeSuite v2.39.0: BriansMail Unread/Read Status Toggle & Unread Badge Counter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
