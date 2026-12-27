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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.58.0 NPER/RATE & Mail Folder Badges");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "telemetry@triados.org", .to = "brian@triados.org",
        .subject = "Orbit Confirmed", .body_plain = "Nominal trajectory."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "brian@triados.org", .to = "director@triados.org",
        .subject = "Flight Summary", .body_plain = "All systems green."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify NPER & RATE in BriansSheets
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    // =NPER(0.005, -386.6560305885655, 20000) -> 60.0
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=NPER(0.005, -386.6560305885655, 20000)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 60.0) < 1e-6);

    // =RATE(60, -386.6560305885655, 20000) -> 0.005 (6% APR / 12)
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=RATE(60, -386.6560305885655, 20000)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 0.005) < 1e-6);

    // 2. Verify BriansMail Folder Message Count Badges
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.toggle_mail_starred(0);
    shell.set_mail_compose_fields("range@triados.org", "Draft Note", "Hold at T-30s");
    (void)shell.save_mail_draft();

    using Folder = bos::ui::WorkspaceShell::MailFolder;
    assert(shell.mail_folder_badge_label(Folder::Inbox) == "Inbox (1)");
    assert(shell.mail_folder_badge_label(Folder::Starred) == "Starred (1)");
    assert(shell.mail_folder_badge_label(Folder::Sent) == "Sent (1)");
    assert(shell.mail_folder_badge_label(Folder::Drafts) == "Drafts (1)");

    std::cout << "BriansOfficeSuite v2.58.0: NPER/RATE Financial Formulas & Mail Folder Count Badges verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
