#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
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

    const auto tmp_recovery = std::filesystem::temp_directory_path() / "bos_crash_recovery_test";
    std::filesystem::remove_all(tmp_recovery);

    // 1. Session 1: Populate Word, Sheets, & Slides, trigger auto-save snapshot, then simulate abrupt crash
    {
        bos::word::WordDocument word_doc("Critical telemetry before power loss.");
        bos::sheets::DependencyGraph dag;
        bos::sheets::BriansDBDriver sql_driver;
        bos::slides::SlideDeckDocument deck;
        bos::mail::MailStoreDocument mail_store;

        bos::ui::WorkspaceShell session1;
        session1.set_recovery_directory(tmp_recovery);
        session1.set_autosave_interval_ms(1000);
        session1.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

        session1.switch_workspace(bos::ui::ActiveApp::Sheets);
        session1.select_sheet_cell(0, 0);
        assert(session1.commit_formula_bar("98.6"));

        session1.switch_workspace(bos::ui::ActiveApp::Slides);
        session1.add_new_slide("Recovery Slide", "Survived abrupt exit");

        // Tick 1000 ms -> triggers automatic .bos snapshot across all bound apps
        assert(session1.tick_autosave_daemon(1000));
        assert(session1.autosave_snapshot_count() >= 3);
        // Intentionally exit scope WITHOUT calling finish_clean_session() to simulate crash
    }

    // 2. Session 2: Fresh workspace detects unclean shutdown snapshot and restores all documents
    bos::word::WordDocument fresh_word("");
    bos::sheets::DependencyGraph fresh_dag;
    bos::sheets::BriansDBDriver fresh_sql;
    bos::slides::SlideDeckDocument fresh_deck;
    bos::mail::MailStoreDocument fresh_mail;

    bos::ui::WorkspaceShell shell;
    shell.set_recovery_directory(tmp_recovery);
    assert(shell.has_pending_crash_recovery());

    shell.bind_models({&fresh_word, nullptr, &fresh_dag, &fresh_sql, &fresh_deck, &fresh_mail});
    assert(shell.recover_from_crash_snapshot());
    assert(!shell.has_pending_crash_recovery());

    assert(fresh_word.buffer().str() == "Critical telemetry before power loss.");
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 0)) - 98.6) < 1e-9);
    assert(fresh_deck.slides().size() == 1 && fresh_deck.slides()[0].title == "Recovery Slide");

    shell.finish_clean_session();
    assert(!shell.has_pending_crash_recovery());
    std::filesystem::remove_all(tmp_recovery);

    std::cout << "BriansOfficeSuite v2.23.0: Auto-Save & Crash-Recovery Snapshot Daemon verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
