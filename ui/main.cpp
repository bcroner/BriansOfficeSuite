#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.6.0 CSV/TSV Export & Import");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Populate Sheet1 with quoted-comma string, numbers, and formula
    shell.select_sheet_cell(0, 0); assert(shell.commit_formula_bar("Component, Grade"));
    shell.select_sheet_cell(1, 0); assert(shell.commit_formula_bar("Mass (kg)"));
    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("Ti-6Al-4V, Aerospace"));
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("12.5"));
    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=B2 * 2"));

    // 2. Export Sheet1 to RFC-4180 CSV
    const auto tmp_csv = std::filesystem::temp_directory_path() / "aerospace_parts.csv";
    std::filesystem::remove(tmp_csv);
    assert(shell.export_active_sheet_csv(tmp_csv.string()));
    assert(std::filesystem::exists(tmp_csv));

    // 3. Import CSV into Sheet2 and verify quoted strings, numbers, and formula evaluation
    const size_t s2 = shell.add_sheet_tab("ImportedCSV");
    assert(s2 == 1);
    assert(shell.import_active_sheet_csv(tmp_csv.string()));
    assert(std::get<std::string>(shell.workbook().sheets()[1].store.get_cell(0, 1)) == "Ti-6Al-4V, Aerospace");
    assert(std::abs(std::get<double>(shell.workbook().sheets()[1].store.get_cell(1, 1)) - 12.5) < 1e-9);
    assert(std::abs(std::get<double>(shell.workbook().sheets()[1].store.get_cell(2, 1)) - 25.0) < 1e-9);

    // 4. Verify TSV (.tsv) delimiter auto-detection on import
    const auto tmp_tsv = std::filesystem::temp_directory_path() / "telemetry.tsv";
    {
        std::ofstream tsv_out(tmp_tsv);
        tsv_out << "Stage\tThrust_kN\tDoubleThrust\n";
        tsv_out << "Booster\t7600\t=B2 + 400\n";
    }
    const size_t s3 = shell.add_sheet_tab("ImportedTSV");
    assert(s3 == 2);
    assert(shell.import_active_sheet_csv(tmp_tsv.string()));
    assert(std::get<std::string>(shell.workbook().sheets()[2].store.get_cell(0, 1)) == "Booster");
    assert(std::abs(std::get<double>(shell.workbook().sheets()[2].store.get_cell(1, 1)) - 7600.0) < 1e-9);
    assert(std::abs(std::get<double>(shell.workbook().sheets()[2].store.get_cell(2, 1)) - 8000.0) < 1e-9);

    std::filesystem::remove(tmp_csv);
    std::filesystem::remove(tmp_tsv);

    std::cout << "BriansOfficeSuite v2.6.0: BriansSheets CSV/TSV Export & Import verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
