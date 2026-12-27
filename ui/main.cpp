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

    const auto tmp_dir = std::filesystem::temp_directory_path() / "bos_direct_bdb_test";
    std::filesystem::remove_all(tmp_dir);
    std::filesystem::create_directories(tmp_dir);

    // 1. Write a binary .bdb table file (BDB_CAT1 + BDB_TBL1 columnar records) directly to disk
    const auto bdb_path = tmp_dir / "aerospace_alloys.bdb";
    assert(bos::sheets::BriansDBDriver::write_binary_bdb_file(
        bdb_path,
        "alloys",
        bos::sheets::SQLResultTable{
            {"name", "density"},
            {
                {std::string("Al-7075"), 2.81},
                {std::string("Ti-6Al-4V"), 4.43},
                {std::string("Inconel-718"), 8.19}
            }
        }
    ));

    // 2. Zero register_table() calls: BriansDBDriver parses the .bdb binary file directly off disk
    bos::word::WordDocument word_doc("BriansOfficeSuite v1.6.0 Direct .bdb Binary Reader");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.refresh_bdb_browser(tmp_dir);

    shell.configure_query_builder({
        "aerospace_alloys.bdb",
        "alloys",
        {"name", "density"},
        "density",
        ">",
        "4.0",
        0
    });
    shell.select_sheet_cell(0, 0);
    assert(shell.execute_query_builder_into_selection());

    assert(std::get<std::string>(sheet.get_cell(0, 0)) == "name");
    assert(std::get<std::string>(sheet.get_cell(1, 0)) == "density");
    assert(std::get<std::string>(sheet.get_cell(0, 1)) == "Ti-6Al-4V");
    assert(std::abs(std::get<double>(sheet.get_cell(1, 1)) - 4.43) < 1e-9);
    assert(std::get<std::string>(sheet.get_cell(0, 2)) == "Inconel-718");
    assert(std::abs(std::get<double>(sheet.get_cell(1, 2)) - 8.19) < 1e-9);

    std::filesystem::remove_all(tmp_dir);

    std::cout << "BriansOfficeSuite v1.6.0: Direct .bdb binary table reader verified without pre-registration.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
