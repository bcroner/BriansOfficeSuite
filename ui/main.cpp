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

    bos::word::WordDocument word_doc("TriadOS Interactive Hit-Testing");
    bos::sheets::ColumnStore sheet;
    sheet.set_number(0, 0, 10.0); // A1
    sheet.set_number(0, 1, 20.0); // A2
    sheet.set_number(0, 2, 30.0); // A3

    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.add_new_slide("Slide One", "graph TD; A --> B;");
    shell.add_new_slide("Slide Two", "graph TD; B --> C;");
    shell.select_slide(0);
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Simulate clicking the "BriansSheets" ribbon tab (tab index 1 -> x = 180, y = 24)
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerClick, 0, 180, 24, 0});
    assert(shell.active_workspace() == bos::ui::ActiveApp::Sheets);

    // 2. Simulate clicking cell A4 (col 0: x = 60, row 3: y = 96 + 3 * 28 + 10 = 190)
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerClick, 0, 60, 190, 0});
    assert(shell.selected_cell_label() == "A4");

    // 3. Type "=SUM(A1:A3)" + Enter via TriadOS keyboard events
    const std::string_view formula = "=SUM(A1:A3)";
    for (char ch : formula) {
        shell.handle_triados_event({bos::ui::TriadEventKind::CharInput, 0, 0, 0, ch});
    }
    shell.handle_triados_event({bos::ui::TriadEventKind::Enter, 0, 0, 0, 0});
    assert(std::abs(std::get<double>(sheet.get_cell(0, 3)) - 60.0) < 1e-9);

    // 4. Simulate clicking the "BriansSlides" ribbon tab (x = 320, y = 24) and clicking "Next" (x = 1100, y = 74)
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerClick, 0, 320, 24, 0});
    assert(shell.active_workspace() == bos::ui::ActiveApp::Slides);
    assert(shell.active_slide_index() == 0);
    shell.handle_triados_event({bos::ui::TriadEventKind::PointerClick, 0, 1100, 74, 0});
    assert(shell.active_slide_index() == 1);

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 1280 && fb.height() == 800);

    std::cout << "BriansOfficeSuite v1.7.0: TriadOS interactive pointer & keyboard hit-testing verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
