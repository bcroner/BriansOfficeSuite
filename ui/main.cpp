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

    const std::string doc_md =
        "# Launch Checklist\n"
        "> Weather & range safety verified GO.\n"
        "1. Pressurize LOX and RP-1 tanks\n"
        "2. Arm flight termination system\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Verify HTML5 export renders <blockquote> and <ol><li>
    const std::string html = shell.render_word_html5("Launch Checklist");
    assert(html.find("<blockquote>Weather &amp; range safety verified GO.</blockquote>") != std::string::npos);
    assert(html.find("<ol>\n<li>Pressurize LOX and RP-1 tanks</li>\n<li>Arm flight termination system</li>\n</ol>") != std::string::npos);

    // 2. Verify RTF export renders indented blockquote and numbered list items
    const std::string rtf = shell.render_word_rtf();
    assert(rtf.find("{\\pard\\li480\\cf2{\\i Weather & range safety verified GO.}\\par}") != std::string::npos);
    assert(rtf.find("{\\pard\\li360\\fi-180 1.\\tab Pressurize LOX and RP-1 tanks\\par}") != std::string::npos);
    assert(rtf.find("{\\pard\\li360\\fi-180 2.\\tab Arm flight termination system\\par}") != std::string::npos);

    std::cout << "BriansOfficeSuite v2.56.0: BriansWord Ordered Lists & Blockquote Styling in HTML5/RTF verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
