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
        "## Flight Readiness Review\n"
        "> All propulsion stations report GO.\n"
        "1. Verify LOX tank pressure\n"
        "2. Enable autosequence\n"
        "---\n"
        "```cpp\n"
        "int thrust_kn = 7600;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to AsciiDoc (.adoc)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto adoc_path = std::filesystem::temp_directory_path() / "bos_flight_review.adoc";
    std::filesystem::remove(adoc_path);
    assert(shell.export_word_asciidoc(adoc_path, "TriadOS Flight Manual"));

    {
        std::ifstream f_ad(adoc_path);
        std::string ad((std::istreambuf_iterator<char>(f_ad)), std::istreambuf_iterator<char>());
        assert(ad.starts_with("= TriadOS Flight Manual\n:toc: left\n"));
        assert(ad.find("== Flight Readiness Review\n") != std::string::npos);
        assert(ad.find("[quote]\n____\nAll propulsion stations report GO.\n____\n") != std::string::npos);
        assert(ad.find(". Verify LOX tank pressure\n. Enable autosequence\n") != std::string::npos);
        assert(ad.find("<<<\n") != std::string::npos);
        assert(ad.find("[source,cpp]\n----\nint thrust_kn = 7600;\n----\n") != std::string::npos);
    }
    std::filesystem::remove(adoc_path);

    // 2. Verify BriansSheets FACT, COMBIN, & PERMUT
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=FACT(5)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 120.0) < 1e-9);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=COMBIN(10, 3)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 120.0) < 1e-9);

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=PERMUT(10, 3)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 720.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.74.0: AsciiDoc Export & FACT/COMBIN/PERMUT verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
