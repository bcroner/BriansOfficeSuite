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
        "# Stage Separation\n"
        "## Telemetry Check\n"
        "> Booster attitude **nominal** (`0.02 deg/s`).\n"
        "1. Command MECO\n"
        "2. Fire separation pneumatics\n"
        "---\n"
        "```cpp\n"
        "bool separated = true;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org", .to = "brian@triados.org",
        .subject = "Orbit Insertion Confirmed", .body_plain = "SECO-1 nominal. Perigee 210 km."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify BriansWord Export to Org-Mode (.org)
    shell.switch_workspace(bos::ui::ActiveApp::Word);
    const auto org_path = std::filesystem::temp_directory_path() / "bos_stage_sep.org";
    std::filesystem::remove(org_path);
    assert(shell.export_word_org(org_path, "TriadOS Flight Notes"));

    {
        std::ifstream f_org(org_path);
        std::string org((std::istreambuf_iterator<char>(f_org)), std::istreambuf_iterator<char>());
        assert(org.starts_with("#+TITLE: TriadOS Flight Notes\n#+OPTIONS: toc:t num:t\n\n"));
        assert(org.find("* Stage Separation\n") != std::string::npos);
        assert(org.find("** Telemetry Check\n") != std::string::npos);
        assert(org.find("#+BEGIN_QUOTE\nBooster attitude *nominal* (~0.02 deg/s~).\n#+END_QUOTE\n") != std::string::npos);
        assert(org.find("-----\n") != std::string::npos);
        assert(org.find("#+BEGIN_SRC cpp\nbool separated = true;\n#+END_SRC\n") != std::string::npos);
    }
    std::filesystem::remove(org_path);

    // 2. Verify BriansMail Message Export to Markdown & Plain Text
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    const auto md_path = std::filesystem::temp_directory_path() / "bos_mail_export.md";
    const auto txt_path = std::filesystem::temp_directory_path() / "bos_mail_export.txt";
    std::filesystem::remove(md_path);
    std::filesystem::remove(txt_path);

    assert(shell.export_selected_mail_markdown(md_path));
    assert(shell.export_selected_mail_text(txt_path));

    {
        std::ifstream f_md(md_path);
        std::string md((std::istreambuf_iterator<char>(f_md)), std::istreambuf_iterator<char>());
        assert(md.find("# Orbit Insertion Confirmed\n") != std::string::npos);
        assert(md.find("- **From:** range@triados.org\n") != std::string::npos);
        assert(md.find("SECO-1 nominal. Perigee 210 km.\n") != std::string::npos);

        std::ifstream f_txt(txt_path);
        std::string txt((std::istreambuf_iterator<char>(f_txt)), std::istreambuf_iterator<char>());
        assert(txt.find("Subject: Orbit Insertion Confirmed\n") != std::string::npos);
    }
    std::filesystem::remove(md_path);
    std::filesystem::remove(txt_path);

    std::cout << "BriansOfficeSuite v2.85.0: BriansWord Org-Mode Export & BriansMail Markdown/Text Export verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
