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

    bos::word::WordDocument word_doc("The microkernal telematry for HyperionX is ready.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Initially flags "microkernal", "telematry", and custom codename "HyperionX"
    auto initial_issues = shell.check_word_spelling();
    assert(initial_issues.size() == 3);
    assert(initial_issues[0].word == "microkernal");
    assert(!initial_issues[0].suggestions.empty() && initial_issues[0].suggestions[0] == "microkernel");

    // 2. Add "HyperionX" to custom dictionary -> only 2 typos remain
    shell.add_word_to_custom_dictionary("HyperionX");
    auto after_dict = shell.check_word_spelling();
    assert(after_dict.size() == 2);

    // 3. Render TriadOS framebuffer and verify crimson spellcheck underline (0xFFEF4444) at y = 86
    auto& fb = shell.render_triados_frame();
    assert(fb.data()[86 * fb.width() + 62] == 0xFFEF4444U);

    // 4. Apply spelling corrections for "microkernal" -> "microkernel" and "telematry" -> "telemetry"
    assert(shell.apply_spelling_correction(after_dict[0], "microkernel"));
    auto remaining = shell.check_word_spelling();
    assert(remaining.size() == 1 && remaining[0].word == "telematry");
    assert(shell.apply_spelling_correction(remaining[0], "telemetry"));

    assert(shell.check_word_spelling().empty());
    assert(word_doc.buffer().str() == "The microkernel telemetry for HyperionX is ready.");

    std::cout << "BriansOfficeSuite v2.17.0: BriansWord Spellcheck & Custom Dictionary verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
