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
        "## Telemetry Spec\n"
        "> Nominal chamber pressure verified.\n"
        "1. Arm ignition bus\n"
        "2. Command stage release\n"
        "```cpp\n"
        "double chamber_bar = 350.0;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to reStructuredText (.rst)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto rst_path = std::filesystem::temp_directory_path() / "bos_telemetry_spec.rst";
    std::filesystem::remove(rst_path);
    assert(shell.export_word_rst(rst_path, "TriadOS Spec"));

    {
        std::ifstream f_rst(rst_path);
        std::string rst((std::istreambuf_iterator<char>(f_rst)), std::istreambuf_iterator<char>());
        assert(rst.starts_with("============\nTriadOS Spec\n============\n"));
        assert(rst.find("Telemetry Spec\n--------------\n") != std::string::npos);
        assert(rst.find("   Nominal chamber pressure verified.\n") != std::string::npos);
        assert(rst.find("#. Arm ignition bus\n#. Command stage release\n") != std::string::npos);
        assert(rst.find(".. code-block:: cpp\n\n   double chamber_bar = 350.0;\n") != std::string::npos);
    }
    std::filesystem::remove(rst_path);

    // 2. Verify BriansSheets GCD & LCM
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("=GCD(48, 18, 30)"));
    assert(std::abs(std::get<double>(st.get_cell(0, 0)) - 6.0) < 1e-9);

    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("=LCM(12, 18)"));
    assert(std::abs(std::get<double>(st.get_cell(1, 0)) - 36.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.76.0: reStructuredText Export & GCD/LCM verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
