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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.46.0 Mail Drafts Folder");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Compose & Auto-Save Draft #1
    shell.set_mail_compose_fields("range@triados.org", "Trajectory Update", "Initial burn window");
    const size_t d0 = shell.save_mail_draft();
    assert(d0 == 0);
    assert(shell.mail_drafts_count() == 1);

    // 2. Edit body and Auto-Save again -> updates Draft #1 in-place (count stays 1)
    shell.set_mail_compose_fields("range@triados.org", "Trajectory Update", "Updated burn window T+120s");
    assert(shell.save_mail_draft() == 0);
    assert(shell.mail_drafts_count() == 1);
    assert(shell.mail_drafts()[0].body == "Updated burn window T+120s");

    // 3. Switch to Drafts folder & reload Draft #1 into Compose buffers
    shell.set_mail_folder(bos::ui::WorkspaceShell::MailFolder::Drafts);
    assert(shell.mail_folder() == bos::ui::WorkspaceShell::MailFolder::Drafts);
    assert(shell.filtered_mail_messages().empty());

    shell.set_mail_compose_fields("", "", "");
    assert(shell.load_mail_draft(0));
    assert(std::string_view(shell.mail_to_buffer()) == "range@triados.org");
    assert(std::string_view(shell.mail_subject_buffer()) == "Trajectory Update");

    // 4. Delete Draft #1 -> Drafts count drops to 0
    assert(shell.delete_mail_draft(0));
    assert(shell.mail_drafts_count() == 0);

    std::cout << "BriansOfficeSuite v2.46.0: BriansMail Drafts Folder & Auto-Save Drafts verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
