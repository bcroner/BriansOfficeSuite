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

    const auto bb_path = std::filesystem::temp_directory_path() / "bos_flight_update.bbcode";
    std::filesystem::remove(bb_path);
    assert(shell.export_word_bbcode(bb_path, "TriadOS Forum Post"));

    {
        std::ifstream f_bb(bb_path);
        std::string bb((std::istreambuf_iterator<char>(f_bb)), std::istreambuf_iterator<char>());
        assert(bb.starts_with("[size=6][b]TriadOS Forum Post[/b][/size]\n\n"));
        assert(bb.find("[size=5][b]Flight Update[/b][/size]\n") != std::string::npos);
        assert(bb.find("[quote]Booster attitude [b]nominal[/b] ([code]0.01 deg/s[/code]).[/quote]\n") != std::string::npos);
        assert(bb.find("[list=1]\n[*]Pressurize LOX tank\n[*]Ignite engines\n[/list]\n") != std::string::npos);
        assert(bb.find("[hr]\n") != std::string::npos);
        assert(bb.find("[code]\nbool liftoff = true;\n[/code]\n") != std::string::npos);
    }
    std::filesystem::remove(bb_path);

    std::cout << "BriansOfficeSuite v2.89.0: BriansWord Export to BBCode Forum Markup (.bbcode) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
