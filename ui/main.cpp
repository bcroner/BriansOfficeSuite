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
        "# Orbital Mechanics\n"
        "## Vis-Viva Equation\n"
        "Velocity: $v^2 = \\mu(2/r - 1/a)$ with **nominal** burn (`Raptor_1`).\n"
        "1. Ignite Stage 1\n"
        "2. Jettison fairing\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto tex_path = std::filesystem::temp_directory_path() / "bos_orbital_mechanics.tex";
    std::filesystem::remove(tex_path);
    assert(shell.export_word_latex(tex_path, "Orbital Mechanics"));

    {
        std::ifstream f_tex(tex_path);
        std::string tex((std::istreambuf_iterator<char>(f_tex)), std::istreambuf_iterator<char>());
        assert(tex.starts_with("\\documentclass[11pt]{article}"));
        assert(tex.find("\\section{Orbital Mechanics}") != std::string::npos);
        assert(tex.find("\\subsection{Vis-Viva Equation}") != std::string::npos);
        assert(tex.find("$v^2 = \\mu(2/r - 1/a)$") != std::string::npos);
        assert(tex.find("\\textbf{nominal}") != std::string::npos);
        assert(tex.find("\\texttt{Raptor\\_1}") != std::string::npos);
        assert(tex.find("\\begin{enumerate}\n  \\item Ignite Stage 1\n  \\item Jettison fairing\n\\end{enumerate}") != std::string::npos);
    }
    std::filesystem::remove(tex_path);

    std::cout << "BriansOfficeSuite v2.62.0: BriansWord Export to LaTeX Source (.tex) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
