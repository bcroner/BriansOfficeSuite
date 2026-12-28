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
        "```cpp\n"
        "double chamber_bar = 350.0;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto hugo_path = std::filesystem::temp_directory_path() / "bos_hugo_post.md";
    std::filesystem::remove(hugo_path);
    assert(shell.export_word_hugo(hugo_path, "Propulsion Telemetry", "2026-12-27T16:39:00-08:00", false));

    {
        std::ifstream f_hg(hugo_path);
        std::string hg((std::istreambuf_iterator<char>(f_hg)), std::istreambuf_iterator<char>());
        assert(hg.starts_with("+++\ntitle = \"Propulsion Telemetry\"\ndate = \"2026-12-27T16:39:00-08:00\"\ndraft = false\n+++\n\n"));
        assert(hg.find("## Propulsion Telemetry\n") != std::string::npos);
        assert(hg.find("{{< hint info >}}\nChamber pressure **nominal** (`350 bar`).\n{{< /hint >}}\n\n") != std::string::npos);
        assert(hg.find("```cpp\ndouble chamber_bar = 350.0;\n```\n") != std::string::npos);
    }
    std::filesystem::remove(hugo_path);

    std::cout << "BriansOfficeSuite v3.13.0: BriansWord Export to Static Hugo Markdown (.md) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
