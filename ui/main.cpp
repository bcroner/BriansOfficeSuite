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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.78.0 BriansMail Quick-Reply Templates");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Stage-1 Chilldown Poll", .body_plain = "Requesting GO/NO-GO for LOX load."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.set_mail_signature("Brian Croner | Flight Director");

    using QR = bos::ui::WorkspaceShell::MailQuickReplyPreset;

    // 1. Built-in AcknowledgedGo quick-reply pre-fills Re: subject, canned text, quote, & signature
    assert(shell.apply_mail_quick_reply(QR::AcknowledgedGo));
    const std::string_view b1(shell.mail_body_buffer());
    assert(b1.starts_with("Copy that — telemetry verified GO. Proceeding with nominal timeline."));
    assert(b1.find("Requesting GO/NO-GO for LOX load.") != std::string_view::npos);
    assert(b1.find("Brian Croner | Flight Director") != std::string_view::npos);

    // 2. Custom quick-reply template
    shell.set_custom_mail_quick_reply("Stand by at T-45s for final range clearance.");
    assert(shell.apply_mail_quick_reply(QR::Custom));
    const std::string_view b2(shell.mail_body_buffer());
    assert(b2.starts_with("Stand by at T-45s for final range clearance."));

    std::cout << "BriansOfficeSuite v2.78.0: BriansMail Message Quick-Reply Templates verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
