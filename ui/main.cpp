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
        "## Synopsis\n"
        "> Run **bos-cli** with `--headless` to verify telemetry.\n"
        "1. Initialize `bos_core`\n"
        "2. Launch rendering loop\n"
        "```sh\n"
        "bos-cli --version\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto man_path = std::filesystem::temp_directory_path() / "bos-cli.1";
    std::filesystem::remove(man_path);
    assert(shell.export_word_manpage(man_path, "bos-cli", "1"));

    {
        std::ifstream f_man(man_path);
        std::string man((std::istreambuf_iterator<char>(f_man)), std::istreambuf_iterator<char>());
        assert(man.starts_with(".TH \"BOS-CLI\" \"1\" \"2026\" \"BriansOfficeSuite\" \"User Manuals\"\n"));
        assert(man.find(".SH SYNOPSIS\n") != std::string::npos);
        assert(man.find(".RS 4\nRun \\fBbos-cli\\fR with \\fC--headless\\fR to verify telemetry.\n.RE\n") != std::string::npos);
        assert(man.find(".IP \"1.\" 4\nInitialize \\fCbos_core\\fR\n.IP \"2.\" 4\nLaunch rendering loop\n") != std::string::npos);
        assert(man.find(".PP\n.nf\nbos-cli --version\n.fi\n") != std::string::npos);
    }
    std::filesystem::remove(man_path);

    std::cout << "BriansOfficeSuite v2.96.0: BriansWord Export to UNIX Man Page Troff Markup (.1) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
