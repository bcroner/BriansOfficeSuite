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

    const std::string sample_md = "# Mission Log\n**Status:** `Nominal`\n";
    bos::word::WordDocument word_doc(sample_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to Markdown (.md) & Plain Text (.txt)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto tmp = std::filesystem::temp_directory_path();
    const auto md_path = tmp / "bos_export_test.md";
    const auto txt_path = tmp / "bos_export_test.txt";
    std::filesystem::remove(md_path);
    std::filesystem::remove(txt_path);

    assert(shell.export_word_markdown(md_path));
    assert(shell.export_word_plaintext(txt_path));

    {
        std::ifstream f_md(md_path);
        std::string got_md((std::istreambuf_iterator<char>(f_md)), std::istreambuf_iterator<char>());
        assert(got_md == sample_md);

        std::ifstream f_txt(txt_path);
        std::string got_txt((std::istreambuf_iterator<char>(f_txt)), std::istreambuf_iterator<char>());
        assert(got_txt == "Mission Log\nStatus: Nominal\n");
    }
    std::filesystem::remove(md_path);
    std::filesystem::remove(txt_path);

    // 2. Verify BriansSheets Cell Data Validation & Dropdown List Constraints
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.set_cell_dropdown_validation(1, 1, {"Nominal", "Hold", "Abort"}); // B2
    const auto opts = shell.cell_dropdown_options(1, 1);
    assert(opts.size() == 3 && opts[0] == "Nominal");

    shell.select_sheet_cell(1, 1); // B2
    assert(shell.commit_formula_bar("Nominal"));
    assert(!shell.commit_formula_bar("UnknownState")); // Rejected by dropdown rule
    assert(std::get<std::string>(shell.workbook().active_sheet().store.get_cell(1, 1)) == "Nominal");

    // Numeric range validation [0, 5000] on C2 (2, 1)
    shell.set_cell_numeric_validation(2, 1, 0.0, 5000.0);
    shell.select_sheet_cell(2, 1);
    assert(shell.commit_formula_bar("4350"));
    assert(!shell.commit_formula_bar("6200")); // Rejected (> 5000)
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(2, 1)) - 4350.0) < 1e-9);

    std::cout << "BriansOfficeSuite v2.43.0: BriansWord Markdown/PlainText Export & BriansSheets Cell Validation verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
