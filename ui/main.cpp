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
        "# Mission Overview\n"
        "> Full-Flow Staged Combustion Architecture.\n"
        "---\n"
        "## Ascent Telemetry\n"
        "1. Liftoff at **T+0.0s**\n"
        "2. MECO at `T+162.0s`\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto rev_path = std::filesystem::temp_directory_path() / "bos_reveal_deck.html";
    std::filesystem::remove(rev_path);
    assert(shell.export_word_reveal_html(rev_path, "TriadOS Flight Deck"));

    {
        std::ifstream f_rv(rev_path);
        std::string rv((std::istreambuf_iterator<char>(f_rv)), std::istreambuf_iterator<char>());
        assert(rv.starts_with("<!DOCTYPE html>\n<html lang=\"en\">"));
        assert(rv.find("<div class=\"reveal\"><div class=\"slides\">") != std::string::npos);
        assert(rv.find("<section class=\"present\">\n<h1>Mission Overview</h1>") != std::string::npos);
        assert(rv.find("<section>\n<h2>Ascent Telemetry</h2>") != std::string::npos);
        assert(rv.find("1 / 2</div>") != std::string::npos);
    }
    std::filesystem::remove(rev_path);

    std::cout << "BriansOfficeSuite v3.6.0: BriansWord Export to Static HTML5 Slide Deck verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
