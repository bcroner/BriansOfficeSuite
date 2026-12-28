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
        "## Flight Telemetry\n"
        "> Booster attitude **nominal** (`0.01 deg/s`).\n"
        "1. Pressurize LOX tank\n"
        "2. Ignite engines\n"
        "```perl\n"
        "my \$thrust = 7600;\n"
        "```\n";

    bos::word::WordDocument word_doc(doc_md);
    bos::sheets::DependencyGraph dag;
    bos::sheets::BriansDBDriver sql_driver;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail_store;

    bos::ui::WorkspaceShell shell;
    shell.bind_models({&word_doc, nullptr, &dag, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Word);

    const auto pod_path = std::filesystem::temp_directory_path() / "bos_flight_telemetry.pod";
    std::filesystem::remove(pod_path);
    assert(shell.export_word_pod(pod_path, "TriadOS::Telemetry"));

    {
        std::ifstream f_pod(pod_path);
        std::string pod((std::istreambuf_iterator<char>(f_pod)), std::istreambuf_iterator<char>());
        assert(pod.starts_with("=pod\n\n=head1 NAME\n\nTriadOS::Telemetry\n\n"));
        assert(pod.find("=head2 Flight Telemetry\n\n") != std::string::npos);
        assert(pod.find("=over 4\n\nBooster attitude B<nominal> (C<0.01 deg/s>).\n\n=back\n\n") != std::string::npos);
        assert(pod.find("=item 1.\n\nPressurize LOX tank\n\n=item 2.\n\nIgnite engines\n\n") != std::string::npos);
        assert(pod.find("  my $thrust = 7600;\n") != std::string::npos);
        assert(pod.ends_with("=cut\n"));
    }
    std::filesystem::remove(pod_path);

    std::cout << "BriansOfficeSuite v2.94.0: BriansWord Export to Perl POD (.pod) verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
