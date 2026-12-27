#include <cassert>
#include <cstdlib>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.2.0 Live Mail Search & Preview");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    mail_store.add_message({
        1,
        "ops@triados.dev",
        "brian@triados.dev",
        "Microkernel IPC Release Notes",
        "# TriadOS v2.2\n- **Zero-copy** shared-memory channels\n- Direct framebuffer blit",
        1735300000
    });
    mail_store.add_message({
        2,
        "telemetry@aero.io",
        "brian@triados.dev",
        "Flight Test Telemetry Summary",
        "<h1>Mach 2.4 Burn</h1><p>Peak chamber pressure: <b>14.8 MPa</b> &amp; nominal.</p><ul><li>Stage 1 OK</li></ul>",
        1735303600
    });

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Mail);

    // 1. Verify full inbox count before filtering
    assert(shell.filtered_mail_messages().size() == 2);

    // 2. Filter via live search bar ("Flight") -> isolates HTML telemetry message
    shell.set_mail_search_query("Flight");
    const auto filtered = shell.filtered_mail_messages();
    assert(filtered.size() == 1);
    assert(filtered[0]->subject == "Flight Test Telemetry Summary");

    // 3. Verify HTML/Markdown preview parser strips tags, decodes &amp;, and classifies headings/bullets
    const auto preview = shell.render_selected_mail_preview();
    assert(!preview.empty());
    assert(preview[0].kind == bos::mail::PreviewLineKind::Heading);
    assert(preview[0].text == "Mach 2.4 Burn");

    bool found_decoded_amp = false;
    bool found_bullet = false;
    for (const auto& line : preview) {
        if (line.text.find("14.8 MPa & nominal.") != std::string::npos) found_decoded_amp = true;
        if (line.kind == bos::mail::PreviewLineKind::Bullet && line.text.find("Stage 1 OK") != std::string::npos) {
            found_bullet = true;
        }
    }
    assert(found_decoded_amp && found_bullet);

    // 4. Render TriadOS framebuffer preview pane
    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 1280 && fb.height() == 800);

    std::cout << "BriansOfficeSuite v2.2.0: Live BriansMail Search Bar & HTML/Markdown Preview verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
