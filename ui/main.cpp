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

    const std::string long_para =
        "Primary orbital insertion burn confirmed nominal across all nine sea-level Raptor engines "
        "with chamber pressures holding steady through max aerodynamic pressure.";

    bos::word::WordDocument word_doc(long_para);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Default Normal margin (76 cols) wraps 158-char paragraph into 3 lines <= 76 chars
    assert(shell.word_wrap_enabled());
    assert(shell.word_page_margin() == bos::word::PageMarginPreset::Normal);
    assert(shell.word_wrap_columns() == 76);
    const auto normal_lines = shell.wrapped_word_lines();
    assert(normal_lines.size() == 3);
    for (const auto& ln : normal_lines) assert(ln.size() <= 76);

    // 2. Wide margin preset (64 cols, left_margin_px = 120) wraps into 3 lines <= 64 chars
    shell.set_word_page_margin(bos::word::PageMarginPreset::Wide);
    assert(shell.word_wrap_columns() == 64);
    const auto wide_lines = shell.wrapped_word_lines();
    assert(wide_lines.size() == 3);
    for (const auto& ln : wide_lines) assert(ln.size() <= 64);

    // Verify TriadOS framebuffer renders the Wide left margin guide (0xFF38BDF8) at x = 116, y = 120
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[120 * fb.width() + 116] == 0xFF38BDF8U);

    // 3. Disabling Word-Wrap keeps the paragraph as 1 single unwrapped line
    shell.set_word_wrap_enabled(false);
    assert(shell.wrapped_word_lines().size() == 1);

    std::cout << "BriansOfficeSuite v2.48.0: BriansWord Document Word-Wrap & Page Margin Preview verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
