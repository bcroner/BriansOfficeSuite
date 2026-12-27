#include <cassert>
#include <cmath>
#include <cstdlib>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v1.8.0 Multi-Table JOIN & Aggregates");
    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;

    sql_driver.register_table("alloys", bos::sheets::SQLResultTable{
        {"name", "category", "density", "supplier_id"},
        {
            {std::string("Ti-6Al-4V"),   std::string("Titanium"), 4.43, 101.0},
            {std::string("Ti-6Al-2Sn"),  std::string("Titanium"), 4.54, 101.0},
            {std::string("Inconel-718"), std::string("Nickel"),   8.19, 102.0}
        }
    });

    sql_driver.register_table("suppliers", bos::sheets::SQLResultTable{
        {"id", "country"},
        {
            {101.0, std::string("USA")},
            {102.0, std::string("Japan")}
        }
    });

    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, &sheet, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);

    // 1. Verify Multi-Table INNER JOIN via =SQL(...)
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar(
        "=SQL(\"SELECT alloys.name, suppliers.country FROM alloys JOIN suppliers ON alloys.supplier_id = suppliers.id WHERE alloys.density > 4.5\")"
    ));
    assert(std::get<std::string>(sheet.get_cell(0, 1)) == "Ti-6Al-2Sn");
    assert(std::get<std::string>(sheet.get_cell(1, 1)) == "USA");
    assert(std::get<std::string>(sheet.get_cell(0, 2)) == "Inconel-718");
    assert(std::get<std::string>(sheet.get_cell(1, 2)) == "Japan");

    // 2. Verify GROUP BY + COUNT(*) + AVG(density) + SUM(density) at cell D1 (col 3, row 0)
    shell.select_sheet_cell(3, 0);
    assert(shell.commit_formula_bar(
        "=SQL(\"SELECT category, COUNT(*), AVG(density), SUM(density) FROM alloys GROUP BY category\")"
    ));
    assert(std::get<std::string>(sheet.get_cell(3, 1)) == "Titanium");
    assert(std::abs(std::get<double>(sheet.get_cell(4, 1)) - 2.0) < 1e-9);
    assert(std::abs(std::get<double>(sheet.get_cell(5, 1)) - 4.485) < 1e-9);
    assert(std::abs(std::get<double>(sheet.get_cell(6, 1)) - 8.97) < 1e-9);

    std::cout << "BriansOfficeSuite v1.8.0: Multi-Table JOIN & SQL Aggregate Engine verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
