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

    const auto tmp_dir = std::filesystem::temp_directory_path() / "bos_bdb_browser_test";
    std::filesystem::remove_all(tmp_dir);
    std::filesystem::create_directories(tmp_dir);

    // 1. Create a sample .bdb catalog file on disk
    const auto bdb_path = tmp_dir / "aerospace_alloys.bdb";
    assert(bos::sheets::BDBCatalog::write_catalog_stub(bdb_path, {
        {"alloys", {"name", "density"}, 3}
    }));

    bos::word::WordDocument word_doc("BriansOfficeSuite v1.4.0");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    sql_driver.register_table("alloys", bos::sheets::SQLResultTable{
        {"name", "density"},
        {
            {std::string("Al-7075"), 2.81},
            {std::string("Ti-6Al-4V"), 4.43},
            {std::string("Inconel-718"), 8.19}
        }
    });

    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 2. Scan directory with BDB File Browser & inspect discovered schema
    shell.refresh_bdb_browser(tmp_dir);
    assert(shell.discovered_bdb_files().size() == 1);
    assert(shell.discovered_bdb_files()[0].filename == "aerospace_alloys.bdb");
    assert(shell.discovered_bdb_files()[0].tables[0].table_name == "alloys");

    // 3. Configure Query Builder (WHERE density > 4.0) and spill results into A1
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
    assert(std::get<std::string>(sheet.get_cell(0, 1)) == "Ti-6Al-4V");
    assert(std::abs(std::get<double>(sheet.get_cell(1, 2)) - 8.19) < 1e-9);

    std::filesystem::remove_all(tmp_dir);

    std::cout << "BriansOfficeSuite v1.4.0: Live BriansDB .bdb File Browser & Query Builder verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
