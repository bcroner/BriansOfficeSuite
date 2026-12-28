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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.99.0 Subject Prefix Tagging & ROMAN/ARABIC");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org",
        .to = "brian@triados.org",
        .subject = "Pad 39A Cryo Load Readiness",
        .body_plain = "Verify LOX chilldown sign-off."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansMail Message Subject Prefix Tagging & Stripping
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    assert(shell.prefix_selected_mail_subject("ACTION"));
    assert(shell.filtered_mail_messages()[0]->subject == "[ACTION] Pad 39A Cryo Load Readiness");

    // Idempotent duplicate tag check
    assert(shell.prefix_selected_mail_subject("[ACTION]"));
    assert(shell.filtered_mail_messages()[0]->subject == "[ACTION] Pad 39A Cryo Load Readiness");

    assert(shell.strip_selected_mail_subject_prefixes());
    assert(shell.filtered_mail_messages()[0]->subject == "Pad 39A Cryo Load Readiness");

    // 2. Verify BriansSheets ROMAN & ARABIC
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("2026")); // A1 = 2026
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=ROMAN(A1)"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "MMXXVI");

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=ARABIC(B1)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 2026.0) < 1e-9);

    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=ARABIC(\"MCMXCIV\")"));
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 1994.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.99.0: Mail Subject Prefix Tagging & ROMAN/ARABIC verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
