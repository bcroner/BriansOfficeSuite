#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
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

    const std::string md =
        "# Flight Readiness Review\n"
        "## Propulsion Telemetry\n"
        "| Engine | Chamber PSI | Status |\n"
        "| --- | --- | --- |\n"
        "| Raptor-1 | 4350 | Nominal |\n";

    bos::word::WordDocument word_doc(md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto out_html = std::filesystem::temp_directory_path() / "bos_frr_export.html";
    std::filesystem::remove(out_html);
    assert(shell.export_word_html(out_html, "FRR Report"));

    std::ifstream in(out_html);
    std::string html((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    assert(html.find("<!DOCTYPE html>") != std::string::npos);
    assert(html.find("<h1>Flight Readiness Review</h1>") != std::string::npos);
    assert(html.find("<h2>Propulsion Telemetry</h2>") != std::string::npos);
    assert(html.find("<th>Engine</th><th>Chamber PSI</th><th>Status</th>") != std::string::npos);
    assert(html.find("<td>Raptor-1</td><td>4350</td><td>Nominal</td>") != std::string::npos);
    std::filesystem::remove(out_html);

    std::cout << "BriansOfficeSuite v2.41.0: BriansWord Standalone HTML5 Exporter verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
