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

    const std::string initial_md =
        "# Mission Overview\n"
        "Flight readiness summary.\n"
        "```cpp\n"
        "# not a markdown heading\n"
        "```\n"
        "## Propulsion System\n"
        "### Turbopump Telemetry\n";

    bos::word::WordDocument word_doc(initial_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Extract headings (# / ## / ###), ignoring fenced code blocks
    const auto headings = shell.extract_word_toc_headings();
    assert(headings.size() == 3);
    assert(headings[0].level == 1 && headings[0].title == "Mission Overview" && headings[0].anchor == "mission-overview");
    assert(headings[1].level == 2 && headings[1].title == "Propulsion System" && headings[1].anchor == "propulsion-system");
    assert(headings[2].level == 3 && headings[2].title == "Turbopump Telemetry" && headings[2].anchor == "turbopump-telemetry");

    // 2. Insert formatted Table of Contents at top of document via PieceTable history
    assert(shell.insert_word_table_of_contents());
    const std::string with_toc = word_doc.buffer().str();
    assert(with_toc.starts_with("## Table of Contents\n\n- [Mission Overview](#mission-overview)\n  - [Propulsion System](#propulsion-system)\n    - [Turbopump Telemetry](#turbopump-telemetry)\n\n"));

    // 3. Verify Undo cleanly reverts TOC insertion
    assert(word_doc.history().undo());
    assert(word_doc.buffer().str() == initial_md);

    std::cout << "BriansOfficeSuite v2.34.0: BriansWord Table of Contents (TOC) Auto-Generator verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
