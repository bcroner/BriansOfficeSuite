#include "check.hpp"
#include <chrono>

int g_failures = 0;

std::vector<TestCase>& all_tests() {
    static std::vector<TestCase> tests;
    return tests;
}

static const std::filesystem::path& temp_dir() {
    static const std::filesystem::path dir = [] {
        const auto d = std::filesystem::temp_directory_path() / ("bos-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(d);
        return d;
    }();
    return dir;
}

std::filesystem::path temp_file(const std::string& name) { return temp_dir() / name; }

int main() {
    int bad = 0;
    for (const auto& t : all_tests()) {
        const int before = g_failures;
        std::cout << t.name << std::endl; // Flushed, so that a crash can be traced to its test
        try {
            t.run();
        } catch (const std::exception& e) {
            ++g_failures;
            std::cerr << t.name << " threw: " << e.what() << "\n";
        }
        if (g_failures != before) { ++bad; std::cerr << "FAILED " << t.name << "\n"; }
    }
    std::error_code ec;
    std::filesystem::remove_all(temp_dir(), ec);
    std::cout << all_tests().size() - static_cast<size_t>(bad) << " of " << all_tests().size() << " tests passed\n";
    return bad == 0 ? 0 : 1;
}
