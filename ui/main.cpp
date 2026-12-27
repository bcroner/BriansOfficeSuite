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

    const std::string chapter_md =
        "# Chapter 1: Propellant Dynamics\n"
        "> Cryogenic LOX & RP-1 transfer.\n"
        "1. Chilldown **main** LOX manifold\n"
        "2. Verify `valve_01` telemetry\n"
        "---\n"
        "## Section 2\n";

    bos::word::WordDocument word_doc(chapter_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto xhtml_path = std::filesystem::temp_directory_path() / "bos_chapter_1.xhtml";
    std::filesystem::remove(xhtml_path);
    assert(shell.export_word_xhtml(xhtml_path, "Chapter 1: Propellant Dynamics"));

    {
        std::ifstream f_xh(xhtml_path);
        std::string xh((std::istreambuf_iterator<char>(f_xh)), std::istreambuf_iterator<char>());
        assert(xh.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"));
        assert(xh.find("xmlns:epub=\"http://idpf.org\"") != std::string::npos);
        assert(xh.find("<section epub:type=\"chapter\">") != std::string::npos);
        assert(xh.find("<h1>Chapter 1: Propellant Dynamics</h1>") != std::string::npos);
        assert(xh.find("<blockquote><p>Cryogenic LOX &amp; RP-1 transfer.</p></blockquote>") != std::string::npos);
        assert(xh.find("<li>Chilldown <strong>main</strong> LOX manifold</li>") != std::string::npos);
        assert(xh.find("<li>Verify <code>valve_01</code> telemetry</li>") != std::string::npos);
        assert(xh.find("<hr />") != std::string::npos);
        assert(xh.find("<h2>Section 2</h2>") != std::string::npos);
    }
    std::filesystem::remove(xhtml_path);

    std::cout << "BriansOfficeSuite v2.71.0: BriansWord Clean XHTML Book Chapter Export verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
