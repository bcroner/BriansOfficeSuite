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

    bos::word::WordDocument word_doc("Stage-1 nominal. Stage-1 telemetry nominal.");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Go/No-Go Poll", .body_plain = "Ready for terminal count."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSheets FIND, SEARCH, UPPER, & LOWER
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Starship-S30"));

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=UPPER(A1)"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "STARSHIP-S30");

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=LOWER(A1)"));
    assert(std::get<std::string>(st.get_cell(2, 0)) == "starship-s30");

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=FIND(\"S30\", A1)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 10.0) < 1e-9);

    shell.select_sheet_cell(4, 0); assert(shell.commit_formula_bar("=SEARCH(\"ship\", A1)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - 5.0) < 1e-9);

    // 2. Verify BriansWord Find & Replace All with Undo/Redo support
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const size_t replaced = shell.replace_all_word_occurrences("nominal", "verified");
    assert(replaced == 2);
    assert(word_doc.buffer().str() == "Stage-1 verified. Stage-1 telemetry verified.");

    // Undo restores last replacement ("Stage-1 verified. Stage-1 telemetry nominal.")
    assert(word_doc.history().undo());
    assert(word_doc.buffer().str() == "Stage-1 verified. Stage-1 telemetry nominal.");

    // 3. Verify BriansMail Signature Auto-Append in Compose Mode
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.set_mail_signature("Brian Croner | Flight Director");
    assert(shell.reply_to_selected_mail());
    const std::string_view composed_body(shell.mail_body_buffer());
    assert(composed_body.find("--\nBrian Croner | Flight Director") != std::string_view::npos);

    std::cout << "BriansOfficeSuite v2.61.0: FIND/SEARCH/UPPER/LOWER, Word Replace-All, & Mail Signature verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
