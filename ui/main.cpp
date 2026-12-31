#include "WorkspaceShell.hpp"
#include <cstring>
#include <memory>

#if defined(BOS_HAS_GUI)
  #include "WorkspaceGui.hpp"
#endif

namespace {

void print_usage() {
    std::cout << "BriansOfficeSuite " BOS_VERSION "\n"
              << "Usage: BriansOfficeSuite [file]              open the window, optionally with a document\n"
              << "       BriansOfficeSuite --headless          check that this build works, without a window\n"
              << "       BriansOfficeSuite --version\n";
}

// A short end-to-end check of the installed program (the full tests are in tests/)
int self_test() {
    namespace fs = std::filesystem;
    int failed = 0;
    const auto check = [&](bool ok, const char* what) {
        std::cout << (ok ? "ok      " : "FAILED  ") << what << "\n";
        failed += ok ? 0 : 1;
    };
    bos::word::WordDocument word("# Title\n\nSome text.");
    bos::sheets::BriansDBDriver sql;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail;
    const auto owned = std::make_unique<bos::ui::WorkspaceShell>(); // Too large for the stack
    bos::ui::WorkspaceShell& shell = *owned;
    shell.bind_models({&word, nullptr, &sql, &deck, &mail});

    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    for (const char* v : {"2", "3", "=A1*A2+1"}) { (void)shell.commit_formula_bar(v); shell.move_sheet_selection(0, 1); }
    shell.select_sheet_cell(0, 0);
    (void)shell.commit_formula_bar("10");
    check(shell.workbook().active_sheet().store.get_cell(0, 2) == bos::sheets::CellValue(31.0), "formulas recalculate");

    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / ("bos-selftest-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir, ec);
    const std::string file = (dir / "book.bos").string();
    check(shell.save_workspace_bos(file), "a workbook can be saved");
    (void)shell.commit_formula_bar("0");
    check(shell.open_workspace_bos(file) && shell.workbook().active_sheet().store.get_cell(0, 2) == bos::sheets::CellValue(31.0), "and opened again");
    check(shell.export_word_docx(dir / "t.docx") && shell.export_word_to_pdf(dir / "t.pdf"), "Word and PDF export");
    shell.set_mail_encryption_password("secret");
    if (bos::core::CryptoBox::available()) check(!mail.serialize_raw().empty() && mail.serialize_raw()[8] == 1, "mail stores can be encrypted");
    fs::remove_all(dir, ec);
    std::cout << "BriansOfficeSuite " BOS_VERSION ", IGDC engine: " << (bos::core::IGDCCodecBridge::has_igdc_engine() ? "yes" : "no")
              << ", OpenSSL: " << (bos::core::CryptoBox::available() ? "yes" : "no") << "\n";
    return failed == 0 ? 0 : 1;
}

constexpr const char* kWelcome =
    "# Welcome to BriansOfficeSuite\n\n"
    "Write on the left; the formatted page is on the right.\n\n"
    "- **Bold**, *italic* and `code` use Markdown marks\n"
    "- Press Ctrl+K (Cmd+K on a Mac) for every command\n"
    "- *File > Export* writes PDF, Word, HTML and more\n\n"
    "| App | What it does |\n| --- | --- |\n| Sheets | Formulas, charts, pivot tables, SQL |\n| Slides | Text, diagrams and charts |\n| Mail | IMAP and SMTP over TLS |\n";

} // namespace

int main(int argc, char** argv) {
    bool headless = false;
    std::string file, shots;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--headless") headless = true;
        else if (arg == "--help" || arg == "-h") { print_usage(); return 0; }
        else if (arg == "--version") { std::cout << "BriansOfficeSuite " BOS_VERSION "\n"; return 0; }
        else if (arg == "--screenshots" && i + 1 < argc) shots = argv[++i]; // For checking the interface: one .bmp per app
        else if (arg == "--gui" || arg.starts_with("-psn_")) continue;       // The window is the default
        else if (arg.starts_with("--")) { std::cerr << "Unknown option " << arg << "\n"; print_usage(); return 2; }
        else file = arg;
    }
    if (headless) return self_test();

#if defined(__TRIADOS__) || defined(BOS_HAS_GUI)
    bos::word::WordDocument word{std::string(kWelcome)};
    bos::sheets::BriansDBDriver sql;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail;
    const auto owned = std::make_unique<bos::ui::WorkspaceShell>(); // Too large for the stack
    bos::ui::WorkspaceShell& shell = *owned;
    deck.add_slide("My presentation").add_textbox({80, 260}, {1120, 240}, "- Click text to select it, drag to move it\n- Edit it on the right");
    shell.bind_models({&word, nullptr, &sql, &deck, &mail});
    const auto settings = bos::core::CrashRecoveryDaemon::default_recovery_dir();
    (void)shell.load_mail_account(settings.parent_path() / "mail_account.txt");
    if (!file.empty() && !shell.open_workspace_bos(file)) std::cerr << "Could not open " << file << "\n";
  #if defined(__TRIADOS__)
    shell.set_recovery_directory(settings);
    return shell.run_triados_compositor_loop();
  #else
    bos::ui::WorkspaceGui gui(shell);
    if (!shots.empty()) {
        bool ok = true;
        for (int i = 0; i < 4; ++i) ok = gui.screenshot(static_cast<bos::ui::ActiveApp>(i), shots + "/app" + std::to_string(i) + ".bmp") && ok;
        return ok ? 0 : 1;
    }
    shell.set_recovery_directory(settings);
    return gui.run();
  #endif
#else
    std::cerr << "This build has no window because SDL2 was missing when it was compiled.\n"
              << "bos-cli converts documents without one.\n";
    return 1;
#endif
}
