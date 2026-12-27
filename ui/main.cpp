#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.19.0 Mail Attachments");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;
    mail_store.add_message({"101", "ops@triados.org", "brian@triados.org", "Flight Brief", "2026-12-27T08:00:00Z", "Attached PDF brief."});

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Create temporary source attachment and pack into message 101
    const auto tmp_dir = std::filesystem::temp_directory_path();
    const auto src_pdf = tmp_dir / "flight_brief.pdf";
    const std::string expected_payload = "%PDF-1.4\n% TriadOS Telemetry Attachment Payload\n%%EOF\n";
    {
        std::ofstream f(src_pdf, std::ios::binary);
        f << expected_payload;
    }

    assert(shell.attach_file_to_mail(101, src_pdf));
    const auto& atts = shell.mail_attachments_for(101);
    assert(atts.size() == 1);
    assert(atts[0].filename == "flight_brief.pdf");
    assert(atts[0].mime_type == "application/pdf");
    assert(atts[0].bytes.size() == expected_payload.size());

    // 2. Pack attachments into IGDC-compressed .bos vault and restore into a fresh WorkspaceShell
    const auto vault_bos = tmp_dir / "mail_vault.bos";
    std::filesystem::remove(vault_bos);
    assert(shell.save_mail_attachments_bos(vault_bos));
    assert(std::filesystem::exists(vault_bos));

    bos::ui::WorkspaceShell restored_shell;
    restored_shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    assert(restored_shell.open_mail_attachments_bos(vault_bos));

    // 3. Extract attachment back to disk and verify byte-for-byte match
    const auto extracted_pdf = tmp_dir / "extracted_flight_brief.pdf";
    std::filesystem::remove(extracted_pdf);
    assert(restored_shell.extract_mail_attachment(101, 0, extracted_pdf));

    std::ifstream in(extracted_pdf, std::ios::binary);
    std::string restored_bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    assert(restored_bytes == expected_payload);

    std::filesystem::remove(src_pdf);
    std::filesystem::remove(vault_bos);
    std::filesystem::remove(extracted_pdf);

    std::cout << "BriansOfficeSuite v2.19.0: BriansMail Attachment Packing & IGDC .bos Extraction verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
