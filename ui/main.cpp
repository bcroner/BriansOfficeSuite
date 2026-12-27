#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.45.0 TODAY/DATEDIF, Slides HTML5, & Mail Reply/Forward");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message(bos::mail::MailMessage{
        .from = "director@triados.org", .to = "brian@triados.org",
        .subject = "T-0 Readiness", .body_plain = "Confirm propellant load status."
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});

    // 1. Verify TODAY() and DATEDIF(start_date, end_date, unit) in BriansSheets
    shell.switch_workspace(bos::ui::ActiveApp::Sheets);
    const auto& st = shell.workbook().active_sheet().store;

    shell.select_sheet_cell(0, 0); // A1
    assert(shell.commit_formula_bar("=TODAY()"));
    const std::string today_str = std::get<std::string>(st.get_cell(0, 0));
    assert(today_str.size() == 10 && today_str[4] == '-' && today_str[7] == '-');

    shell.select_sheet_cell(0, 1); assert(shell.commit_formula_bar("2025-01-15")); // A2
    shell.select_sheet_cell(1, 1); assert(shell.commit_formula_bar("2026-12-27")); // B2

    shell.select_sheet_cell(2, 1); assert(shell.commit_formula_bar("=DATEDIF(A2, B2, \"D\")")); // C2 -> 711 days
    assert(std::abs(std::get<double>(st.get_cell(2, 1)) - 711.0) < 1e-9);

    shell.select_sheet_cell(3, 1); assert(shell.commit_formula_bar("=DATEDIF(A2, B2, \"M\")")); // D2 -> 23 months
    assert(std::abs(std::get<double>(st.get_cell(3, 1)) - 23.0) < 1e-9);

    shell.select_sheet_cell(4, 1); assert(shell.commit_formula_bar("=DATEDIF(A2, B2, \"Y\")")); // E2 -> 1 year
    assert(std::abs(std::get<double>(st.get_cell(4, 1)) - 1.0) < 1e-9);

    // 2. Verify BriansSlides Export Presentation Deck to Standalone HTML5 Slideshow
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.set_slide_master_theme(bos::slides::SlideThemeKind::Blueprint);
    shell.add_new_slide("Orbital Flight Plan", "Stage separation at T+162s");
    shell.set_active_slide_notes("Verify range safety telemetry.");

    const auto slide_html_path = std::filesystem::temp_directory_path() / "bos_slides_export.html";
    std::filesystem::remove(slide_html_path);
    assert(shell.export_slides_html(slide_html_path));
    {
        std::ifstream f(slide_html_path);
        std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        assert(html.find("<!DOCTYPE html>") != std::string::npos);
        assert(html.find("Orbital Flight Plan") != std::string::npos);
        assert(html.find("Verify range safety telemetry.") != std::string::npos);
        assert(html.find("ArrowRight") != std::string::npos);
    }
    std::filesystem::remove(slide_html_path);

    // 3. Verify BriansMail Reply & Forward Thread Pre-Fill
    shell.switch_workspace(bos::ui::ActiveApp::Mail);
    assert(shell.reply_to_selected_mail());
    assert(std::string_view(shell.mail_to_buffer()) == "director@triados.org");
    assert(std::string_view(shell.mail_subject_buffer()) == "Re: T-0 Readiness");

    assert(shell.forward_selected_mail());
    assert(std::string_view(shell.mail_to_buffer()).empty());
    assert(std::string_view(shell.mail_subject_buffer()) == "Fwd: T-0 Readiness");

    std::cout << "BriansOfficeSuite v2.45.0: TODAY/DATEDIF, Slides HTML5 Slideshow, & Mail Reply/Forward verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
