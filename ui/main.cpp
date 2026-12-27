#include <cassert>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>
#include "ZipArchiveReader.hpp"
#include "WordEngine.hpp"
#include "BriansDBDriver.hpp"
#include "SheetImporter.hpp"
#include "SlideDeck.hpp"
#include "MailEngine.hpp"
#include "MailNetClient.hpp"
#include "WorkspaceShell.hpp"

namespace {
std::vector<uint8_t> make_test_zip(const std::vector<std::pair<std::string, std::string>>& files) {
    std::vector<uint8_t> zip;
    struct CDRecord { std::string name; uint32_t size; uint32_t offset; };
    std::vector<CDRecord> cd;

    auto append_u16 = [&](uint16_t v) {
        size_t p = zip.size(); zip.resize(p + 2); std::memcpy(zip.data() + p, &v, 2);
    };
    auto append_u32 = [&](uint32_t v) {
        size_t p = zip.size(); zip.resize(p + 4); std::memcpy(zip.data() + p, &v, 4);
    };

    for (const auto& [name, content] : files) {
        uint32_t offset = static_cast<uint32_t>(zip.size());
        append_u32(0x04034B50U);
        append_u16(20); append_u16(0); append_u16(0);
        append_u16(0); append_u16(0); append_u32(0);
        append_u32(static_cast<uint32_t>(content.size()));
        append_u32(static_cast<uint32_t>(content.size()));
        append_u16(static_cast<uint16_t>(name.size()));
        append_u16(0);
        zip.insert(zip.end(), name.begin(), name.end());
        zip.insert(zip.end(), content.begin(), content.end());
        cd.push_back(CDRecord{name, static_cast<uint32_t>(content.size()), offset});
    }

    uint32_t cd_offset = static_cast<uint32_t>(zip.size());
    for (const auto& rec : cd) {
        append_u32(0x02014B50U);
        append_u16(20); append_u16(20); append_u16(0); append_u16(0);
        append_u16(0); append_u16(0); append_u32(0);
        append_u32(rec.size); append_u32(rec.size);
        append_u16(static_cast<uint16_t>(rec.name.size()));
        append_u16(0); append_u16(0); append_u16(0); append_u16(0);
        append_u32(0); append_u32(rec.offset);
        zip.insert(zip.end(), rec.name.begin(), rec.name.end());
    }
    uint32_t cd_size = static_cast<uint32_t>(zip.size()) - cd_offset;

    append_u32(0x06054B50U);
    append_u16(0); append_u16(0);
    append_u16(static_cast<uint16_t>(cd.size()));
    append_u16(static_cast<uint16_t>(cd.size()));
    append_u32(cd_size); append_u32(cd_offset); append_u16(0);
    return zip;
}
} // namespace

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    // 1. Verify ZIP/Deflate multi-sheet .xlsx archive unpacker
    const auto tmp_xlsx = std::filesystem::temp_directory_path() / "multi_test.xlsx";
    {
        auto raw_zip = make_test_zip({
            {"xl/sharedStrings.xml", "<sst><si><t>Alloy</t></si><si><t>Inconel</t></si></sst>"},
            {"xl/worksheets/sheet1.xml", "<worksheet><sheetData><row><c t=\"s\"><v>0</v></c></row><row><c t=\"s\"><v>1</v></c></row></sheetData></worksheet>"},
            {"xl/worksheets/sheet2.xml", "<worksheet><sheetData><row><c><v>42.5</v></c></row></sheetData></worksheet>"}
        });
        std::ofstream out(tmp_xlsx, std::ios::binary);
        out.write(reinterpret_cast<const char*>(raw_zip.data()), static_cast<std::streamsize>(raw_zip.size()));
    }

    std::unordered_map<std::string, bos::sheets::ColumnStore> sheets;
    auto import_res = bos::sheets::SheetImporter::import_xlsx_archive(tmp_xlsx, sheets);
    assert(import_res.success && import_res.sheets_imported == 2);
    assert(std::get<std::string>(sheets["sheet1"].get_cell(0, 1)) == "Inconel");
    assert(std::get<double>(sheets["sheet2"].get_cell(0, 0)) == 42.5);
    std::filesystem::remove(tmp_xlsx);

    // 2. Verify BriansMail IMAP/SMTP wire protocol builders
    const std::string imap_cmd = bos::mail::IMAPClient::format_login_cmd(1, "brian@brians.dev", "secret");
    assert(imap_cmd == "A1 LOGIN \"brian@brians.dev\" \"secret\"\r\n");

    bos::mail::MailMessage outbound;
    outbound.from = "brian@brians.dev";
    outbound.to = "team@brians.dev";
    outbound.subject = "TriadOS Release";
    outbound.body_plain = "Bare-metal build green.";
    const std::string smtp_payload = bos::mail::SMTPClient::build_rfc5322_payload(outbound);
    assert(smtp_payload.find("Subject: TriadOS Release\r\n") != std::string::npos);

    // 3. Verify Dear ImGui WorkspaceShell model binding & panel switcher
    bos::word::WordDocument doc("BriansWord Workspace Active");
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;
    mail_store.add_message(outbound);

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&doc, &sheets["sheet1"], &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    assert(shell.panels().size() == 5 && shell.panels()[2].visible);

    std::cout << "BriansOfficeSuite v0.4.0: ZIP/Deflate XLSX unpacker, IMAP/SMTP client, and ImGui WorkspaceShell verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
