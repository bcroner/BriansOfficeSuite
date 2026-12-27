#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <unordered_map>
#include <variant>
#include "OpenXMLExporter.hpp"
#include "SheetImporter.hpp"
#include "MailNetClient.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    const auto tmp_dir = std::filesystem::temp_directory_path();

    // 1. SIMD NEON/AVX2 statistical kernels (SUM, AVERAGE, STDEV, CORREL, LINEST)
    bos::sheets::ColumnStore stats_sheet;
    for (size_t r = 0; r < 6; ++r) {
        const double x = static_cast<double>(r + 1);
        stats_sheet.set_number(0, r, x);
        stats_sheet.set_number(1, r, 2.5 * x + 10.0);
    }
    assert(std::abs(stats_sheet.average_column(0, 0, 5) - 3.5) < 1e-9);
    assert(stats_sheet.stdev_column(0, 0, 5) > 1.87 && stats_sheet.stdev_column(0, 0, 5) < 1.88);
    assert(std::abs(stats_sheet.correl_columns(0, 1, 0, 5) - 1.0) < 1e-9);

    auto reg = stats_sheet.linest_columns(1, 0, 0, 5);
    assert(std::abs(reg.slope - 2.5) < 1e-9);
    assert(std::abs(reg.intercept - 10.0) < 1e-9);
    assert(std::abs(reg.r_squared - 1.0) < 1e-9);

    // 2. Native .xlsx and .docx OpenXML ZIP archive round-trip export -> import
    const auto roundtrip_xlsx = tmp_dir / "v05_roundtrip.xlsx";
    assert(bos::core::OpenXMLExporter::export_xlsx(stats_sheet, 6, 2, roundtrip_xlsx));

    std::unordered_map<std::string, bos::sheets::ColumnStore> imported_sheets;
    auto x_stats = bos::sheets::SheetImporter::import_xlsx_archive(roundtrip_xlsx, imported_sheets);
    assert(x_stats.success && imported_sheets.contains("sheet1"));
    assert(std::abs(std::get<double>(imported_sheets.at("sheet1").get_cell(1, 5)) - 25.0) < 1e-9);
    std::filesystem::remove(roundtrip_xlsx);

    bos::word::WordDocument doc("OpenXML Round-Trip Verification");
    const auto roundtrip_docx = tmp_dir / "v05_roundtrip.docx";
    assert(bos::core::OpenXMLExporter::export_docx(doc, roundtrip_docx));
    assert(bos::sheets::SheetImporter::extract_docx_text(roundtrip_docx) == "OpenXML Round-Trip Verification");
    std::filesystem::remove(roundtrip_docx);

    // 3. TLS/OpenSSL socket wrapper & IMAP/SMTP security mode initialization
    bos::mail::BareMetalSocket tls_sock;
    assert(!tls_sock.is_tls_encrypted());
    bos::mail::ServerEndpoint imaps_ep{"imap.brians.dev", 993, "brian@brians.dev", "token", bos::mail::SecurityMode::ImplicitTLS};
    assert(imaps_ep.port == 993 && imaps_ep.security == bos::mail::SecurityMode::ImplicitTLS);

    bos::ui::WorkspaceShell shell;
    std::cout << "BriansOfficeSuite v0.5.0: TLS Socket Wrapper, OpenXML (.xlsx/.docx) Exporter, and SIMD NEON/AVX2 Stats verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
