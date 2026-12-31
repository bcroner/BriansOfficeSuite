#include <cstdlib>
#pragma once
#include "EnglishWords.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace bos::core {

struct MisspelledSpan {
    size_t offset{0};
    size_t length{0};
    std::string word;
    std::vector<std::string> suggestions;
};

class SpellChecker {
public:
    SpellChecker() {
        seed_core_vocabulary();
    }

    [[nodiscard]] static std::filesystem::path default_custom_dict_path() {
#if defined(_WIN32)
        const char* home = std::getenv("USERPROFILE");
#else
        const char* home = std::getenv("HOME");
#endif
        const std::filesystem::path base = (home != nullptr && *home != '\0')
            ? std::filesystem::path(home)
            : std::filesystem::current_path();
        return base / ".briansofficesuite" / "custom_dict.txt";
    }

    size_t load_custom_dictionary(const std::filesystem::path& filepath = default_custom_dict_path()) {
        std::ifstream in(filepath);
        if (!in) return 0;
        size_t loaded = 0;
        std::string line;
        while (std::getline(in, line)) {
            std::string low = normalize(line);
            if (!low.empty()) {
                custom_words_.insert(low);
                dictionary_.insert(std::move(low));
                ++loaded;
            }
        }
        return loaded;
    }

    bool save_custom_dictionary(const std::filesystem::path& filepath = default_custom_dict_path()) const {
        std::error_code ec;
        if (filepath.has_parent_path()) {
            std::filesystem::create_directories(filepath.parent_path(), ec);
        }
        std::ofstream out(filepath, std::ios::trunc);
        if (!out) return false;

        std::vector<std::string> sorted(custom_words_.begin(), custom_words_.end());
        std::sort(sorted.begin(), sorted.end());
        for (const auto& w : sorted) {
            out << w << '\n';
        }
        return out.good();
    }

    void add_custom_word(std::string_view word) {
        std::string low = normalize(word);
        if (!low.empty()) {
            custom_words_.insert(low);
            dictionary_.insert(std::move(low));
        }
    }

    [[nodiscard]] bool is_custom_word(std::string_view word) const {
        return custom_words_.contains(normalize(word));
    }

    size_t load_system_dictionary(const std::filesystem::path& dict_path = "/usr/share/dict/words",
                                  size_t max_words = 1000000) {
        std::ifstream in(dict_path);
        if (!in) return 0;
        size_t loaded = 0;
        std::string line;
        while (loaded < max_words && std::getline(in, line)) {
            std::string low = normalize(line);
            if (low.size() >= 2 && low.size() <= 24) {
                dictionary_.insert(std::move(low));
                ++loaded;
            }
        }
        return loaded;
    }

    [[nodiscard]] bool is_known_word(std::string_view word) const {
        if (word.size() <= 1) return true;
        bool has_digit = false;
        for (unsigned char ch : word) {
            if (std::isdigit(ch)) has_digit = true;
        }
        if (has_digit) return true;

        const std::string low = normalize(word);
        if (low.empty() || dictionary_.contains(low)) return true;
        if (low.size() > 3 && low.ends_with('s') && dictionary_.contains(low.substr(0, low.size() - 1))) return true;
        if (low.size() > 4 && low.ends_with("ed") && dictionary_.contains(low.substr(0, low.size() - 2))) return true;
        if (low.size() > 5 && low.ends_with("ing") && dictionary_.contains(low.substr(0, low.size() - 3))) return true;
        return false;
    }

    [[nodiscard]] std::vector<std::string> suggest(std::string_view word, size_t max_results = 3) const {
        const std::string low = normalize(word);
        if (low.empty()) return {};

        struct Candidate {
            int dist;
            std::string term;
        };
        std::vector<Candidate> matches;
        for (const auto& dict_word : dictionary_) {
            if (std::abs(static_cast<int>(dict_word.size()) - static_cast<int>(low.size())) > 2) continue;
            const int d = levenshtein_distance(low, dict_word);
            if (d <= 2) {
                matches.push_back({d, dict_word});
            }
        }
        std::sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) {
            if (a.dist != b.dist) return a.dist < b.dist;
            return a.term < b.term;
        });

        std::vector<std::string> out;
        for (size_t i = 0; i < std::min(max_results, matches.size()); ++i) {
            out.push_back(std::move(matches[i].term));
        }
        return out;
    }

    [[nodiscard]] std::vector<MisspelledSpan> check_text(std::string_view text, bool with_suggestions = true) const {
        std::vector<MisspelledSpan> spans;
        size_t i = 0;
        while (i < text.size()) {
            if (std::isalpha(static_cast<unsigned char>(text[i]))) {
                size_t end = i;
                while (end < text.size() &&
                       (std::isalpha(static_cast<unsigned char>(text[end])) || text[end] == '\'')) {
                    ++end;
                }
                const std::string_view token = text.substr(i, end - i);
                // Words with non-English letters are left alone
                const bool foreign = (end < text.size() && (static_cast<unsigned char>(text[end]) & 0x80U) != 0) ||
                                     (i > 0 && (static_cast<unsigned char>(text[i - 1]) & 0x80U) != 0);
                if (!foreign && !is_known_word(token)) {
                    spans.push_back({i, end - i, std::string(token), with_suggestions ? suggest(token, 3) : std::vector<std::string>{}});
                }
                i = end;
            } else {
                ++i;
            }
        }
        return spans;
    }

private:
    [[nodiscard]] static std::string normalize(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (unsigned char ch : sv) {
            if (std::isalpha(ch)) out.push_back(static_cast<char>(std::tolower(ch)));
        }
        return out;
    }

    [[nodiscard]] static int levenshtein_distance(std::string_view a, std::string_view b) {
        const size_t n = a.size();
        const size_t m = b.size();
        std::vector<int> prev(m + 1), cur(m + 1);
        for (size_t j = 0; j <= m; ++j) prev[j] = static_cast<int>(j);

        for (size_t i = 1; i <= n; ++i) {
            cur[0] = static_cast<int>(i);
            for (size_t j = 1; j <= m; ++j) {
                const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
                cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            }
            std::swap(prev, cur);
        }
        return prev[m];
    }

    void seed_core_vocabulary() {
        std::string word;
        std::string ending;
        size_t shared = 0;
        const auto commit = [&] {
            if (ending.empty() && word.empty()) return;
            word = word.substr(0, shared) + ending;
            dictionary_.insert(normalize(word));
        };
        for (const char* const* chunk = kEnglishWordChunks; *chunk != nullptr; ++chunk) {
            for (const char* c = *chunk; *c != '\0'; ++c) {
                const bool digit = *c >= '0' && *c <= '9';
                if (!digit && !(*c >= 'A' && *c <= 'Z')) { ending.push_back(*c); continue; }
                commit();
                shared = static_cast<size_t>(digit ? *c - '0' : *c - 'A' + 10);
                ending.clear();
            }
        }
        commit();
        static constexpr const char* kCoreWords[] = {
            "a", "an", "and", "are", "as", "at", "be", "by", "for", "from", "has", "have",
            "in", "is", "it", "its", "of", "on", "or", "that", "the", "this", "to", "with",
            "achieves", "across", "aerospace", "alpha", "analysis", "application",
            "architecture", "briansdb", "briansmail", "briansofficesuite", "brianssheets",
            "briansslides", "briansword", "build", "cell", "chart", "clipboard", "code",
            "column", "compression", "data", "database", "document", "engine", "export",
            "file", "flight", "formula", "frame", "function", "hardware", "header", "igdc",
            "import", "index", "inline", "insert", "ipc", "kernel", "latex", "layout",
            "live", "local", "markdown", "memory", "mermaid", "microkernel", "model",
            "native", "network", "office", "page", "panel", "pdf", "performance", "preview",
            "query", "range", "ready", "release", "render", "report", "row", "save", "search",
            "sheet", "slide", "sort", "spellcheck", "storage", "summary", "system",
            "table", "telemetry", "text", "thread", "triados", "vector", "window",
            "word", "workbook", "workspace", "workspaces", "zero", "zerocopy"
        };
        for (const char* w : kCoreWords) {
            dictionary_.insert(w);
        }
    }

    std::unordered_set<std::string> dictionary_;
    std::unordered_set<std::string> custom_words_;
};

} // namespace bos::core
