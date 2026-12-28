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
        "## Flight Telemetry Log\n"
        "> Chamber pressure **nominal** (`350 bar`).\n"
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
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto jek_path = std::filesystem::temp_directory_path() / "2026-12-27-flight-telemetry.md";
    std::filesystem::remove(jek_path);
    assert(shell.export_word_jekyll(jek_path, "Flight Telemetry Log", "post", "2026-12-27 16:37:00 -0800"));

    {
        std::ifstream f_jk(jek_path);
        std::string jk((std::istreambuf_iterator<char>(f_jk)), std::istreambuf_iterator<char>());
        assert(jk.starts_with("---\nlayout: post\ntitle: \"Flight Telemetry Log\"\ndate: 2026-12-27 16:37:00 -0800\n---\n\n"));
        assert(jk.find("## Flight Telemetry Log\n") != std::string::npos);
        assert(jk.find("{% highlight cpp %}\ndouble chamber_bar = 350.0;\n{% endhighlight %}\n") != std::string::npos);
    }
    std::filesystem::remove(jek_path);

    std::cout << "BriansOfficeSuite v3.11.0: BriansWord Export to Static Jekyll Markdown (.md) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
