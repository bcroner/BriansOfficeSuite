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
        "## Propulsion Telemetry\n"
        "> Chamber pressure **nominal** (`350 bar`).\n"
        "1. Open LOX main valve\n"
        "2. Ignite preburner\n"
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

    const auto wiki_path = std::filesystem::temp_directory_path() / "bos_propulsion_telemetry.wiki";
    std::filesystem::remove(wiki_path);
    assert(shell.export_word_mediawiki(wiki_path, "TriadOS Wiki"));

    {
        std::ifstream f_wk(wiki_path);
        std::string wk((std::istreambuf_iterator<char>(f_wk)), std::istreambuf_iterator<char>());
        assert(wk.starts_with("= TriadOS Wiki =\n\n"));
        assert(wk.find("== Propulsion Telemetry ==\n") != std::string::npos);
        assert(wk.find("<blockquote>Chamber pressure '''nominal''' (<code>350 bar</code>).</blockquote>\n") != std::string::npos);
        assert(wk.find("# Open LOX main valve\n# Ignite preburner\n") != std::string::npos);
        assert(wk.find("----\n") != std::string::npos);
        assert(wk.find("<syntaxhighlight lang=\"cpp\">\nbool liftoff = true;\n</syntaxhighlight>\n") != std::string::npos);
    }
    std::filesystem::remove(wiki_path);

    std::cout << "BriansOfficeSuite v2.81.0: BriansWord Export to MediaWiki Markup (.wiki) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
