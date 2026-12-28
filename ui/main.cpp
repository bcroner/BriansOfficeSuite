#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

    const std::string doc_md =
        "## Flight Update\n"
        "> Booster attitude **nominal** (`0.01 deg/s`).\n"
        "1. Pressurize LOX tank\n"
        "2. Ignite engines\n"
        "---\n"
        "```cpp\n"
        "bool liftoff = true;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto cr_path = std::filesystem::temp_directory_path() / "bos_flight_update.creole";
    std::filesystem::remove(cr_path);
    assert(shell.export_word_creole(cr_path, "TriadOS Creole Wiki"));

    {
        std::ifstream f_cr(cr_path);
        std::string cr((std::istreambuf_iterator<char>(f_cr)), std::istreambuf_iterator<char>());
        assert(cr.starts_with("= TriadOS Creole Wiki =\n\n"));
        assert(cr.find("== Flight Update ==\n") != std::string::npos);
        assert(cr.find("> Booster attitude **nominal** ({{{0.01 deg/s}}}).\n") != std::string::npos);
        assert(cr.find("# Pressurize LOX tank\n# Ignite engines\n") != std::string::npos);
        assert(cr.find("----\n") != std::string::npos);
        assert(cr.find("{{{\nbool liftoff = true;\n}}}\n") != std::string::npos);
    }
    std::filesystem::remove(cr_path);

    std::cout << "BriansOfficeSuite v2.91.0: BriansWord Export to Creole Wiki Markup (.creole) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
