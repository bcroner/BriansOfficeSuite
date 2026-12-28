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
        "# TriadOS v3.0.0 Release Notes\n"
        "## Propulsion Telemetry\n"
        "> Chamber pressure **nominal** (`350 bar`).\n"
        "1. Chilldown main LOX manifold\n"
        "2. Ignite full-flow preburners\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to Single-File HTML5 Reader (.html)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto html_path = std::filesystem::temp_directory_path() / "bos_v3_reader.html";
    std::filesystem::remove(html_path);
    assert(shell.export_word_reader_html(html_path, "TriadOS v3.0.0 Reader"));

    {
        std::ifstream f_ht(html_path);
        std::string ht((std::istreambuf_iterator<char>(f_ht)), std::istreambuf_iterator<char>());
        assert(ht.starts_with("<!DOCTYPE html>\n<html lang=\"en\" data-theme=\"dark\">"));
        assert(ht.find("href=\"#sec-1\">TriadOS v3.0.0 Release Notes</a>") != std::string::npos);
        assert(ht.find("<h2 id=\"sec-2\">Propulsion Telemetry</h2>") != std::string::npos);
        assert(ht.find("id=\"theme-btn\"") != std::string::npos);
    }
    std::filesystem::remove(html_path);

    // 2. Verify BriansSheets BASE & DECIMAL Radix Conversion Functions
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=BASE(255, 16, 4)"));
    assert(std::get<std::string>(st.get_cell(0, 0)) == "00FF");

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=BASE(42, 2, 8)"));
    assert(std::get<std::string>(st.get_cell(1, 0)) == "00101010");

    shell.select_sheet_cell(2, 0); assert(shell.commit_formula_bar("=DECIMAL(A1, 16)"));
    assert(std::abs(std::get<double>(st.get_cell(2, 0)) - 255.0) < 1e-9);

    shell.select_sheet_cell(3, 0); assert(shell.commit_formula_bar("=DECIMAL(B1, 2)"));
    assert(std::abs(std::get<double>(st.get_cell(3, 0)) - 42.0) < 1e-9);

    std::cout << "BriansOfficeSuite v3.0.0: Single-File HTML5 Reader & BASE/DECIMAL Radix Functions verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
