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

    const std::string multi_page_doc =
        "# Page 1: Executive Summary\n"
        "Mission parameters verified.\n"
        "---\n"
        "# Page 2: Propulsion Telemetry\n"
        "Chamber pressure nominal.\n"
        "---\n"
        "# Page 3: Flight Sign-Off\n"
        "All stations GO.\n";

    bos::word::WordDocument word_doc(multi_page_doc);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Verify --- Page Break pagination splits into 3 pages
    const auto pages = shell.paginate_word_pages();
    assert(pages.size() == 3);
    assert(pages[0][0] == "# Page 1: Executive Summary");
    assert(pages[1][0] == "# Page 2: Propulsion Telemetry");
    assert(pages[2][0] == "# Page 3: Flight Sign-Off");

    // 2. Enable Print Preview & navigate to Page 2
    shell.set_word_print_preview(true);
    assert(shell.word_print_preview());
    shell.set_current_word_page(1);
    assert(shell.current_word_page() == 1);

    // Verify TriadOS framebuffer renders the white paper sheet (0xFFF8FAFC) at (150, 110)
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[110 * fb.width() + 150] == 0xFFF8FAFCU);

    // 3. Insert an additional --- page break via undoable history -> 4 pages total
    assert(shell.insert_word_page_break());
    assert(shell.word_page_count() == 4);

    std::cout << "BriansOfficeSuite v2.50.0: BriansWord Document Print Preview & Page Break (---) Pagination verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
