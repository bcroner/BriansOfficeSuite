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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.42.0 Substring, Math, & Mail Contacts");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "telemetry@triados.org", .to = "brian@triados.org",
        .subject = "Orbital Insertion", .body_plain = "SECO-1 nominal."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Verify LEFT, RIGHT, MID, & LEN in BriansSheets
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("STARSHIP-24"));
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=LEFT(A1, 8)"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "STARSHIP");

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=RIGHT(A1, 2)"));
    assert(std::get<std::string>(st.get_cell(2, 0)) == "24");

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=MID(A1, 5, 4)"));
    assert(std::get<std::string>(st.get_cell(3, 0)) == "SHIP");

    shell.select_sheet_cell(4, 0); assert(shell.commit_formula_bar("=LEN(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - 11.0) < 1e-9);

    // 2. Verify ROUND, ABS, FLOOR, & CEILING in BriansSheets
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("-42.738"));

    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("=ROUND(A2, 2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - (-42.74)) < 1e-9);

    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=ABS(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 42.738) < 1e-9);

    shell.select_sheet_cell(3, 1); assert(shell.commit_formula_bar("=FLOOR(47.8, 5)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 1)) - 45.0) < 1e-9);

    shell.select_sheet_cell(4, 1); assert(shell.commit_formula_bar("=CEILING(47.2, 5)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 1)) - 50.0) < 1e-9);

    // 3. Verify BriansMail Contact Address Book Auto-Complete
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.add_mail_contact("Flight Director", "director@triados.org");
    const auto matches = shell.suggest_mail_recipients("dir");
    assert(matches.size() == 1);
    assert(matches[0].email == "director@triados.org");
    shell.apply_mail_recipient_suggestion(matches[0].email);

    const auto indexed_matches = shell.suggest_mail_recipients("telemetry");
    assert(!indexed_matches.empty());
    assert(indexed_matches[0].email == "telemetry@triados.org");

    std::cout << "BriansOfficeSuite v2.42.0: LEFT/RIGHT/MID/LEN, ROUND/ABS/FLOOR/CEILING, & Mail Auto-Complete verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
