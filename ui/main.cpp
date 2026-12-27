#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.0.0 Production Release");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify Multi-Sheet Tabs (Sheet1 & Sheet2 isolated ColumnStores)
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("42"));
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 0)) - 42.0) < 1e-9);

    const size_t s2 = shell.add_sheet_tab("Sheet2");
    assert(s2 == 1 && shell.workbook().sheet_count() == 2);
    shell.select_sheet_cell(0, 0);
    assert(shell.commit_formula_bar("99"));
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 0)) - 99.0) < 1e-9);

    assert(shell.select_sheet_tab(0));
    assert(std::abs(std::get<double>(shell.workbook().active_sheet().store.get_cell(0, 0)) - 42.0) < 1e-9);

    // 2. Verify Multi-Page Slide Deck Export to PDF
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Slide 1: Kernel Architecture", "graph TD; A[Microkernel] --> B[IPC];");
    shell.add_new_slide("Slide 2: Storage Engine", "graph TD; C[BriansDB] --> D[IGDC];");

    const auto tmp_pdf = std::filesystem::temp_directory_path() / "v2_slides_deck.pdf";
    std::filesystem::remove(tmp_pdf);
    assert(shell.export_slides_to_pdf(tmp_pdf));
    assert(std::filesystem::exists(tmp_pdf));

    std::ifstream pdf_in(tmp_pdf, std::ios::binary);
    std::string pdf_bytes((std::istreambuf_iterator<char>(pdf_in)), std::istreambuf_iterator<char>());
    assert(pdf_bytes.starts_with("%PDF-1.4"));
    assert(pdf_bytes.find("/Count 2") != std::string::npos);
    assert(pdf_bytes.find("Slide 1: Kernel Architecture") != std::string::npos);
    assert(pdf_bytes.find("Slide 2: Storage Engine") != std::string::npos);
    std::filesystem::remove(tmp_pdf);

    std::cout << "BriansOfficeSuite v2.0.0: Multi-Sheet Tabs & Multi-Page Slides PDF Export verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
