#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <variant>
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

    bos::word::WordDocument word_doc("Initial draft");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify Live BriansWord Interactive Editor + Undo/Redo
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    shell.commit_word_editor_text("Updated specification with $$E = mc^2$$ equation.");
    assert(word_doc.buffer().str() == "Updated specification with $$E = mc^2$$ equation.");
    assert(word_doc.buffer().extract_latex_blocks().size() == 1);
    assert(shell.word_undo());
    assert(word_doc.buffer().str() == "Initial draft");
    assert(shell.word_redo());
    assert(word_doc.buffer().str() == "Updated specification with $$E = mc^2$$ equation.");

    // 2. Verify Live BriansSlides Interactive Deck & Mermaid Editor
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    const size_t s_idx = shell.add_new_slide("System Overview", "graph TD; A[UI] --> B[Core];");
    assert(s_idx == 0 && deck.slides().size() == 1);
    assert(shell.build_active_slide_diagrams()[0].nodes.size() == 2);

    shell.update_active_slide("Expanded Overview", "graph TD; A[UI] --> B[Core]; B[Core] --> C[IGDC];");
    assert(deck.slides()[0].title == "Expanded Overview");
    assert(shell.build_active_slide_diagrams()[0].nodes.size() == 3);

    std::cout << "BriansOfficeSuite v1.1.0: Live Word & Slides interactive editors verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
