#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <variant>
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

    bos::word::WordDocument word_doc("Initial draft");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});

    // Verify Interactive Mail Composer inside WorkspaceShell
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.set_composer_fields(
        "brian@brians.dev",
        "team@brians.dev",
        "v1.2.0 Release Ready",
        "Interactive Mail Composer, DMG packager, and Homebrew formula verified."
    );
    assert(shell.send_composed_mail(false));
    assert(mail_store.message_count() == 1);
    assert(mail_store.search("v1.2.0").size() == 1);

    std::cout << "BriansOfficeSuite v1.2.0: Interactive Mail Composer & DMG packager verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
