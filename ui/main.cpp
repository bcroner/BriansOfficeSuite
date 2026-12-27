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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.73.0 Inverse Trig & Mail Snooze Tag");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "T-0 Weather Briefing", .body_plain = "Follow up at 09:00 tomorrow."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSheets DEGREES, RADIANS, ASIN, ACOS, & ATAN
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    // =RADIANS(180) -> PI
    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=RADIANS(180)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 3.14159265358979323846) < 1e-12);

    // =DEGREES(A1) -> 180.0
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=DEGREES(A1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 180.0) < 1e-10);

    // =DEGREES(ASIN(0.5)) -> 30.0
    shell.select_sheet_cell(2, 0); // C1
    assert(shell.commit_formula_bar("=ASIN(0.5)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - (3.14159265358979323846 / 6.0)) < 1e-12);

    // =ACOS(0.5) -> PI/3
    shell.select_sheet_cell(3, 0); // D1
    assert(shell.commit_formula_bar("=ACOS(0.5)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - (3.14159265358979323846 / 3.0)) < 1e-12);

    // =ATAN(1) -> PI/4
    shell.select_sheet_cell(4, 0); // E1
    assert(shell.commit_formula_bar("=ATAN(1)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - (3.14159265358979323846 / 4.0)) < 1e-12);

    // 2. Verify BriansMail Message Snooze / Follow-Up Reminder Tag
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    assert(!shell.mail_snooze_reminder(0).has_value());

    shell.snooze_mail_message(0, "Tomorrow 09:00");
    const auto rem = shell.mail_snooze_reminder(0);
    assert(rem.has_value() && *rem == "Tomorrow 09:00");

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    shell.unsnooze_mail_message(0);
    assert(!shell.mail_snooze_reminder(0).has_value());

    std::cout << "BriansOfficeSuite v2.73.0: Inverse Trig Functions & Mail Snooze Tag verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
