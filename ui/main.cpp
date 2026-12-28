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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.14.0 Mail Cc / Bcc Recipient Toggle");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Default Cc/Bcc visibility is false
    assert(!shell.mail_cc_bcc_visible());

    // 2. Setting Cc and Bcc recipients auto-reveals the Cc/Bcc fields
    shell.set_mail_cc_recipient("propulsion@triados.org");
    shell.set_mail_bcc_recipient("flight-archive@triados.org");
    assert(shell.mail_cc_bcc_visible());
    assert(shell.mail_cc_recipient() == "propulsion@triados.org");
    assert(shell.mail_bcc_recipient() == "flight-archive@triados.org");

    // 3. Sending composed email embeds Cc & Bcc headers and clears buffers
    assert(shell.send_composed_mail("range@triados.org", "T-0 Go Poll", "All stations GO."));
    assert(shell.mail_cc_recipient().empty());
    assert(shell.mail_bcc_recipient().empty());

    const auto msgs = mail_store.search("T-0 Go Poll");
    assert(msgs.size() == 1);
    assert(msgs[0]->body_plain.find("Cc: propulsion@triados.org\n") != std::string::npos);
    assert(msgs[0]->body_plain.find("Bcc: flight-archive@triados.org\n") != std::string::npos);

    std::cout << "BriansOfficeSuite v3.14.0: BriansMail Cc / Bcc Recipient Toggle verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
