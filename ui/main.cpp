#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

    const std::string doc_md =
        "## Flight Telemetry\n"
        "> Booster attitude **nominal** (`0.01 deg/s`).\n"
        "1. Pressurize LOX tank\n"
        "2. Ignite engines\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to Textile Markup (.textile)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto tex_path = std::filesystem::temp_directory_path() / "bos_telemetry.textile";
    std::filesystem::remove(tex_path);
    assert(shell.export_word_textile(tex_path, "TriadOS Manual"));

    {
        std::ifstream f_tx(tex_path);
        std::string tx((std::istreambuf_iterator<char>(f_tx)), std::istreambuf_iterator<char>());
        assert(tx.starts_with("h1. TriadOS Manual\n\n"));
        assert(tx.find("h2. Flight Telemetry\n\n") != std::string::npos);
        assert(tx.find("bq. Booster attitude *nominal* (@0.01 deg/s@).\n\n") != std::string::npos);
        assert(tx.find("# Pressurize LOX tank\n# Ignite engines\n") != std::string::npos);
    }
    std::filesystem::remove(tex_path);

    // 2. Verify BriansSheets RAND, RANDBETWEEN, & QUOTIENT
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=RAND()"));
    const double r_val = std::get<double>(st.get_cell(0, 0));
    assert(r_val >= 0.0 && r_val < 1.0);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=RANDBETWEEN(10, 20)"));
    const double rb_val = std::get<double>(st.get_cell(1, 0));
    assert(rb_val >= 10.0 && rb_val <= 20.0 && std::abs(rb_val - std::trunc(rb_val)) < 1e-9);

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=QUOTIENT(17, 5)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 3.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.86.0: Textile Markup Export & RAND/RANDBETWEEN/QUOTIENT verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
