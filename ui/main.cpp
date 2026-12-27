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

    const std::string sample_md =
        "# Flight Plan\n"
        "## Propulsion\n"
        "Status: **Nominal** (`Raptor-1`)\n";

    bos::word::WordDocument word_doc(sample_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto rtf_path = std::filesystem::temp_directory_path() / "bos_flight_plan.rtf";
    std::filesystem::remove(rtf_path);
    assert(shell.export_word_rtf(rtf_path));

    {
        std::ifstream f_rtf(rtf_path);
        std::string rtf((std::istreambuf_iterator<char>(f_rtf)), std::istreambuf_iterator<char>());
        assert(rtf.starts_with("{\\rtf1\\ansi\\deff0"));
        assert(rtf.find("{\\cf2\\b\\fs36 Flight Plan}\\par") != std::string::npos);
        assert(rtf.find("{\\cf2\\b\\fs30 Propulsion}\\par") != std::string::npos);
        assert(rtf.find("Status: {\\b Nominal} ({\\f1 Raptor-1})\\par") != std::string::npos);
    }
    std::filesystem::remove(rtf_path);

    std::cout << "BriansOfficeSuite v2.47.0: BriansWord Export to Rich Text Format (RTF) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
