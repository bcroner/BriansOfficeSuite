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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.10.0 Mail EML RFC-5322 Export");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "range@triados.org",
        .to = "brian@triados.org",
        .subject = "T-0 Flight Readiness Sign-Off",
        .body_plain = "All telemetry channels verified nominal for liftoff."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    const auto eml_path = std::filesystem::temp_directory_path() / "bos_flight_readiness.eml";
    std::filesystem::remove(eml_path);
    assert(shell.export_selected_mail_eml(eml_path));

    {
        std::ifstream f_eml(eml_path, std::ios::binary);
        std::string eml((std::istreambuf_iterator<char>(f_eml)), std::istreambuf_iterator<char>());
        assert(eml.find("Date: Sun, 27 Dec 2026 16:36:00 -0800\r\n") != std::string::npos);
        assert(eml.find("From: range@triados.org\r\n") != std::string::npos);
        assert(eml.find("To: brian@triados.org\r\n") != std::string::npos);
        assert(eml.find("Subject: T-0 Flight Readiness Sign-Off\r\n") != std::string::npos);
        assert(eml.find("MIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\n") != std::string::npos);
        assert(eml.find("\r\n\r\nAll telemetry channels verified nominal for liftoff.\r\n") != std::string::npos);
    }
    std::filesystem::remove(eml_path);

    std::cout << "BriansOfficeSuite v3.10.0: BriansMail Message Export to RFC-5322 EML verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
