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

    const std::string doc_md =
        "# Propellant Burn Analysis\n"
        "Verify specific impulse across throttle points.\n"
        "```python\n"
        "isp_vac = 350.0\n"
        "print(f\"Isp = {isp_vac} s\")\n"
        "```\n"
        "## Conclusion\n"
        "Stage performance nominal.\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto nb_path = std::filesystem::temp_directory_path() / "bos_propellant_burn.ipynb";
    std::filesystem::remove(nb_path);
    assert(shell.export_word_ipynb(nb_path, "python3"));

    {
        std::ifstream f_nb(nb_path);
        std::string nb((std::istreambuf_iterator<char>(f_nb)), std::istreambuf_iterator<char>());
        assert(nb.find("\"nbformat\": 4,") != std::string::npos);
        assert(nb.find("\"cell_type\": \"markdown\",") != std::string::npos);
        assert(nb.find("\"cell_type\": \"code\",") != std::string::npos);
        assert(nb.find("isp_vac = 350.0\\n") != std::string::npos);
        assert(nb.find("print(f\\\"Isp = {isp_vac} s\\\")") != std::string::npos);
        assert(nb.find("## Conclusion\\n") != std::string::npos);
    }
    std::filesystem::remove(nb_path);

    std::cout << "BriansOfficeSuite v3.4.0: BriansWord Export to Jupyter Notebook JSON (.ipynb) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
