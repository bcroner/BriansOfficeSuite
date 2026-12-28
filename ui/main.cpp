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

    bos::word::WordDocument word_doc("BriansOfficeSuite v3.9.0 Slide Master Bullet Style");
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);
    shell.add_new_slide("Ascent Checklist", "Chilldown -> Pressurization -> Ignition");

    using Bullet = bos::ui::WorkspaceShell::SlideBulletStyle;

    // 1. Default bullet style is Disc ("* ")
    assert(shell.slide_bullet_style() == Bullet::Disc);
    assert(shell.slide_bullet_prefix() == "* ");

    // 2. Switch to Square ("[#] ")
    shell.set_slide_bullet_style(Bullet::Square);
    assert(shell.slide_bullet_style() == Bullet::Square);
    assert(shell.slide_bullet_prefix() == "[#] ");

    // 3. Switch to Arrow ("=> ")
    shell.set_slide_bullet_style(Bullet::Arrow);
    assert(shell.slide_bullet_style() == Bullet::Arrow);
    assert(shell.slide_bullet_prefix() == "=> ");

    auto& fb = shell.render_triados_frame();
    assert(fb.width() == 800 && fb.height() == 600);

    std::cout << "BriansOfficeSuite v3.9.0: BriansSlides Slide Master Bullet Style verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
