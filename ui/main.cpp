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
        "## Telemetry Capsule\n"
        "> Booster attitude **nominal** (`0.01 deg/s`).\n"
        "1. Pressurize LOX tank\n"
        "2. Ignite engines\n"
        "[Flight Log Archive](gemini://triados.org/logs/flight-01.gmi)\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to Gemini Protocol Gemtext (.gmi)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto gmi_path = std::filesystem::temp_directory_path() / "bos_telemetry_capsule.gmi";
    std::filesystem::remove(gmi_path);
    assert(shell.export_word_gemtext(gmi_path, "TriadOS Gemini Capsule"));

    {
        std::ifstream f_gm(gmi_path);
        std::string gm((std::istreambuf_iterator<char>(f_gm)), std::istreambuf_iterator<char>());
        assert(gm.starts_with("# TriadOS Gemini Capsule\n\n"));
        assert(gm.find("## Telemetry Capsule\n") != std::string::npos);
        assert(gm.find("> Booster attitude nominal (0.01 deg/s).\n") != std::string::npos);
        assert(gm.find("* Pressurize LOX tank\n* Ignite engines\n") != std::string::npos);
        assert(gm.find("=> gemini://triados.org/logs/flight-01.gmi Flight Log Archive\n") != std::string::npos);
    }
    std::filesystem::remove(gmi_path);

    // 2. Verify BriansSheets BITAND, BITOR, BITXOR, BITLSHIFT, & BITRSHIFT
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=BITAND(13, 10)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 8.0) < 1e-9);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=BITOR(12, 10)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 14.0) < 1e-9);

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=BITXOR(13, 10)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 7.0) < 1e-9);

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=BITLSHIFT(3, 4)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 48.0) < 1e-9);

    shell.select_sheet_cell(4, 0); assert(shell.commit_formula_bar("=BITRSHIFT(48, 3)"));
    assert(std::abs(std::get<double>(st.get_cell(4, 0)) - 6.0) < 1e-9);

    std::cout << "BriansOfficeSuite v3.1.0: Gemini Gemtext Export & Bitwise Functions verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
