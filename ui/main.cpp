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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.70.0 Trig, Log/Exp, & Mail Archive");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Post-Flight Telemetry Log", .body_plain = "Archive after mission review."
    });
    mail_store.add_message(bos::mail::MailMessage{
        .from = "director@triados.org", .to = "brian@triados.org",
        .subject = "Next Launch Manifest", .body_plain = "Active flight manifest."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSheets PI, SIN, COS, TAN, EXP, LN, LOG10, & LOG
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=PI()"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 3.14159265358979323846) < 1e-12);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=SIN(0)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 0.0) < 1e-12);

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=COS(0)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 1.0) < 1e-12);

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=TAN(0)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 0.0) < 1e-12);

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("=EXP(1)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 1)) - std::exp(1.0)) < 1e-12);

    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("=LN(A2)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 1.0) < 1e-12);

    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=LOG10(1000)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 3.0) < 1e-12);

    shell.select_sheet_cell(3, 1); assert(shell.commit_formula_bar("=LOG(256, 2)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 1)) - 8.0) < 1e-12);

    // 2. Verify BriansMail Message Archive Folder & Toggle
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    using Folder = bos::ui::WorkspaceShell::MailFolder;

    assert(shell.mail_folder_badge_label(Folder::Inbox) == "Inbox (2)");
    assert(shell.mail_folder_badge_label(Folder::Archive) == "Archive (0)");

    shell.toggle_mail_archived(0);
    assert(shell.is_mail_archived(0));
    assert(shell.mail_folder_badge_label(Folder::Inbox) == "Inbox (1)");
    assert(shell.mail_folder_badge_label(Folder::Archive) == "Archive (1)");

    shell.set_mail_folder(Folder::Archive);
    const auto arch_msgs = shell.filtered_mail_messages();
    assert(arch_msgs.size() == 1);
    assert(arch_msgs[0]->subject == "Post-Flight Telemetry Log");

    shell.toggle_mail_archived(0);
    assert(!shell.is_mail_archived(0));
    assert(shell.mail_folder_badge_label(Folder::Inbox) == "Inbox (2)");

    std::cout << "BriansOfficeSuite v2.70.0: Trig, Log/Exp Formulas & Mail Archive Folder verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
