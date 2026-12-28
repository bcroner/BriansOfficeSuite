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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.7.0 Mail Body Find-and-Highlight Counter");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "propulsion@triados.org",
        .to = "brian@triados.org",
        .subject = "LOX Manifold Chilldown Status",
        .body_plain = "Main lox valve opened at T-35m. Secondary LOX bleed line nominal."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Empty find query returns 0 matches
    assert(shell.mail_body_find_query().empty());
    assert(shell.count_selected_mail_matches() == 0);

    // 2. Case-insensitive query "LOX" matches 3 times across subject + body
    shell.set_mail_body_find_query("LOX");
    assert(shell.mail_body_find_query() == "LOX");
    assert(shell.count_selected_mail_matches() == 3);

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    // 3. Clearing query resets match counter to 0
    shell.clear_mail_body_find_query();
    assert(shell.count_selected_mail_matches() == 0);

    std::cout << "BriansOfficeSuite v3.7.0: BriansMail Body Find-and-Highlight Counter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
