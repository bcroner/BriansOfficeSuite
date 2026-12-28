#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class OrgModeExporter {
public:
    [[nodiscard]] static std::string to_org(std::string_view markdown,
                                            std::string_view doc_title = "BriansWord Document") {
        std::string org;
        org.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(doc_title);
        if (!title_tr.empty()) {
            org += "#+TITLE: " + std::string(title_tr) + "\n";
            org += "#+OPTIONS: toc:t num:t\n\n";
        }

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (!in_code) {
                    const std::string_view lang = trim(tr.substr(3));
                    if (lang.empty()) {
                        org += "#+BEGIN_SRC\n";
                    } else {
                        org += "#+BEGIN_SRC " + std::string(lang) + "\n";
                    }
                    in_code = true;
                } else {
                    org += "#+END_SRC\n\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                org.append(raw);
                org.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                org.push_back('\n');
                continue;
            }

            if (tr.starts_with("### ")) {
                org += "*** " + format_inline(trim(tr.substr(4))) + "\n";
            } else if (tr.starts_with("## ")) {
                org += "** " + format_inline(trim(tr.substr(3))) + "\n";
            } else if (tr.starts_with("# ")) {
                org += "* " + format_inline(trim(tr.substr(2))) + "\n";
            } else if (tr.starts_with("> ")) {
                org += "#+BEGIN_QUOTE\n" + format_inline(trim(tr.substr(2))) + "\n#+END_QUOTE\n";
            } else if (tr == "---") {
                org += "-----\n";
            } else {
                org += format_inline(tr) + "\n";
            }
        }

        if (in_code) org += "#+END_SRC\n";
        return org;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string org = to_org(markdown, doc_title);
        out.write(org.data(), static_cast<std::streamsize>(org.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string format_inline(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 24);
        bool bold = false;
        bool code = false;

        for (size_t i = 0; i < sv.size(); ++i) {
            if (!code && i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                out.push_back('*');
                bold = !bold;
                ++i;
                continue;
            }
            if (sv[i] == '`') {
                out.push_back('~');
                code = !code;
                continue;
            }
            out.push_back(sv[i]);
        }
        if (code) out.push_back('~');
        if (bold) out.push_back('*');
        return out;
    }

    [[nodiscard]] static std::vector<std::string_view> split_lines(std::string_view text) {
        std::vector<std::string_view> out;
        size_t pos = 0;
        while (pos <= text.size()) {
            const size_t nl = text.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            out.push_back(line);
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        return out;
    }

    [[nodiscard]] static std::string_view trim(std::string_view sv) noexcept {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    }
};

} // namespace bos::word
