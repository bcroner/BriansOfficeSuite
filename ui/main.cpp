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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.18.0 Mail Priority Color-Coded Badge Pill");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org",
        .to = "brian@triados.org",
        .subject = "T-0 Ignition Telemetry",
        .body_plain = "Chamber pressure nominal at 350 bar."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    using Prio = bos::ui::WorkspaceShell::MailPriority;

    // 1. Default Normal priority uses Cyan badge pill (0xFF38BDF8)
    assert(shell.mail_priority_argb(0) == 0xFF38BDF8U);
    assert(shell.mail_priority_label(0) == "NORMAL");
    assert(shell.selected_mail_priority_argb() == 0xFF38BDF8U);

    // 2. High priority switches badge pill to Red/Coral (0xFFEF4444) and renders in TriadOS framebuffer
    shell.set_mail_priority(0, Prio::High);
    assert(shell.mail_priority_argb(0) == 0xFFEF4444U);
    assert(shell.mail_priority_label(0) == "HIGH");
    assert(shell.selected_mail_priority_argb() == 0xFFEF4444U);

    auto& fb = shell.render_triados_frame();
    assert(fb.data()[135 * fb.width() + 650] == 0xFFEF4444U);

    // 3. Low priority switches badge pill to Slate (0xFF94A3B8)
    shell.set_mail_priority(0, Prio::Low);
    assert(shell.mail_priority_argb(0) == 0xFF94A3B8U);
    assert(shell.mail_priority_label(0) == "LOW");

    std::cout << "BriansOfficeSuite v3.18.0: BriansMail Priority Color-Coded Badge Pill verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
