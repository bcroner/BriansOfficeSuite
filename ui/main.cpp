#include <cassert>
#include <cstdlib>
#include <cstring>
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

    bos::word::WordDocument word_doc("BriansOfficeSuite v2.3.0 Shared-Memory IPC");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    // 1. Initialize TriadOS Window Backend with zero-copy shared-memory IPC channel
    auto& backend = shell.triados_backend();
    assert(backend.create_window("TriadOS IPC Test", 1280, 800, "bos_triad_ipc_v23"));
    assert(backend.shared_memory().is_mapped());
    assert(std::memcmp(backend.shared_memory().header()->magic, "BOS_SHM1", 8) == 0);

    (void)shell.render_triados_frame();
    backend.present_frame();
    assert(backend.shared_memory().header()->width == 1280);
    assert(backend.shared_memory().header()->height == 800);
    assert(backend.shared_memory().header()->frame_seq == 1);
    assert(backend.shared_memory().header()->dirty_flag == 1);

    // 2. Dispatch WindowResize event (1600x900) and verify shared-memory buffer resizes cleanly
    shell.handle_triados_event({bos::ui::TriadEventKind::WindowResize, 0, 0, 0, 0, 1600, 900});
    auto& fb_resized = shell.render_triados_frame();
    backend.present_frame();

    assert(fb_resized.width() == 1600 && fb_resized.height() == 900);
    assert(backend.shared_memory().header()->width == 1600);
    assert(backend.shared_memory().header()->height == 900);
    assert(backend.shared_memory().header()->stride_bytes == 1600 * 4);
    assert(backend.shared_memory().header()->frame_seq == 1);
    assert(backend.shared_memory().pixel_buffer() != nullptr);

    backend.destroy_window();
    assert(!backend.shared_memory().is_mapped());

    std::cout << "BriansOfficeSuite v2.3.0: TriadOS Shared-Memory IPC & WindowResize verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
