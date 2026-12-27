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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.65.0 CHOOSE/SWITCH & Mail CC/BCC");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansSheets CHOOSE & SWITCH
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("2"));       // A1 = 2
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("GO"));      // A2 = "GO"

    // =CHOOSE(A1, "Hold", "Terminal Count", "Liftoff") -> "Terminal Count"
    shell.select_sheet_cell(1, 0); // B1
    assert(shell.commit_formula_bar("=CHOOSE(A1, \"Hold\", \"Terminal Count\", \"Liftoff\")"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "Terminal Count");

    // =SWITCH(A2, "HOLD", 0, "GO", 100, -1) -> 100
    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("=SWITCH(A2, \"HOLD\", 0, \"GO\", 100, -1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 1)) - 100.0) < 1e-9);

    // =SWITCH("UNKNOWN", "HOLD", 0, "GO", 100, -1) -> -1 (default fallback)
    shell.select_sheet_cell(1, 2); // B3
    assert(shell.commit_formula_bar("=SWITCH(\"UNKNOWN\", \"HOLD\", 0, \"GO\", 100, -1)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 2)) - (-1.0)) < 1e-9);

    // 2. Verify BriansMail CC / BCC Recipients Support in Compose Mode
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    shell.set_mail_compose_fields("director@triados.org", "Flight Readiness Sign-Off", "All stations GO.");
    shell.set_mail_cc_bcc("propulsion@triados.org", "archive@triados.org");
    assert(std::string_view(shell.mail_cc_buffer()) == "propulsion@triados.org");
    assert(std::string_view(shell.mail_bcc_buffer()) == "archive@triados.org");

    assert(shell.send_composed_mail());
    const auto cc_bcc = shell.mail_cc_bcc_for_message(0);
    assert(cc_bcc.has_value());
    assert(cc_bcc->cc == "propulsion@triados.org");
    assert(cc_bcc->bcc == "archive@triados.org");

    std::cout << "BriansOfficeSuite v2.65.0: BriansSheets CHOOSE/SWITCH & BriansMail CC/BCC verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
