#include <cassert>
#include <cstdlib>
#include <filesystem>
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

    bos::word::WordDocument word_doc("StarhopperV2 and KestrelEngine pass telematry.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    const auto tmp_dict = std::filesystem::temp_directory_path() / "bos_test_custom_dict.txt";
    std::filesystem::remove(tmp_dict);

    // 1. Session A: Add domain terms -> automatically persisted to custom_dict.txt
    {
        bos::ui::WorkspaceShell shell_a(tmp_dict);
        shell_a.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
        shell_a.switch_workspace(bos::ui::ActiveApp::Word);

        assert(shell_a.check_word_spelling().size() == 3);
        shell_a.add_word_to_custom_dictionary("StarhopperV2");
        shell_a.add_word_to_custom_dictionary("KestrelEngine");
        assert(std::filesystem::exists(tmp_dict));
        assert(shell_a.check_word_spelling().size() == 1);
    }

    // 2. Session B (Simulated Restart): New WorkspaceShell auto-loads custom_dict.txt on startup
    bos::ui::WorkspaceShell shell(tmp_dict);
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto issues_after_restart = shell.check_word_spelling();
    assert(issues_after_restart.size() == 1);
    assert(issues_after_restart[0].word == "telematry");

    std::filesystem::remove(tmp_dict);

    std::cout << "BriansOfficeSuite v2.20.0: Persistent Custom Dictionary (~/.briansofficesuite/custom_dict.txt) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
