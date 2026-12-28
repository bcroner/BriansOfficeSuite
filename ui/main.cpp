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
        "## Flight Telemetry\n"
        "> Booster attitude **nominal** (`0.01 deg/s`).\n"
        "1. Pressurize LOX tank\n"
        "2. Ignite engines\n"
        "---\n"
        "```rust\n"
        "let thrust_kn: u32 = 7600;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto typ_path = std::filesystem::temp_directory_path() / "bos_flight_telemetry.typ";
    std::filesystem::remove(typ_path);
    assert(shell.export_word_typst(typ_path, "TriadOS Typst Report"));

    {
        std::ifstream f_typ(typ_path);
        std::string typ((std::istreambuf_iterator<char>(f_typ)), std::istreambuf_iterator<char>());
        assert(typ.starts_with("#set document(title: \"TriadOS Typst Report\")\n"));
        assert(typ.find("== Flight Telemetry\n") != std::string::npos);
        assert(typ.find("#quote(block: true)[Booster attitude *nominal* (`0.01 deg/s`).]\n") != std::string::npos);
        assert(typ.find("+ Pressurize LOX tank\n+ Ignite engines\n") != std::string::npos);
        assert(typ.find("#pagebreak()\n") != std::string::npos);
        assert(typ.find("```rust\nlet thrust_kn: u32 = 7600;\n```\n") != std::string::npos);
    }
    std::filesystem::remove(typ_path);

    std::cout << "BriansOfficeSuite v2.98.0: BriansWord Export to Typst Markup (.typ) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
