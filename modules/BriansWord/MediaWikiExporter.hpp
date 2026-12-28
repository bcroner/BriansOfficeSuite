#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class MediaWikiExporter {
public:
    [[nodiscard]] static std::string to_mediawiki(std::string_view markdown,
                                                  std::string_view doc_title = "BriansWord Document") {
        std::string wiki;
        wiki.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(doc_title);
        if (!title_tr.empty()) {
            wiki += "= " + std::string(title_tr) + " =\n\n";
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
                        wiki += "<pre>\n";
                    } else {
                        wiki += "<syntaxhighlight lang=\"" + std::string(lang) + "\">\n";
                    }
                    in_code = true;
                } else {
                    wiki += "</syntaxhighlight>\n\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                wiki.append(raw);
                wiki.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                wiki.push_back('\n');
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                wiki += "# " + format_inline(*item) + "\n";
                continue;
            }

            if (tr.starts_with("### ")) {
                wiki += "=== " + format_inline(trim(tr.substr(4))) + " ===\n";
            } else if (tr.starts_with("## ")) {
                wiki += "== " + format_inline(trim(tr.substr(3))) + " ==\n";
            } else if (tr.starts_with("# ")) {
                wiki += "== " + format_inline(trim(tr.substr(2))) + " ==\n";
            } else if (tr.starts_with("> ")) {
                wiki += "<blockquote>" + format_inline(trim(tr.substr(2))) + "</blockquote>\n";
            } else if (tr == "---") {
                wiki += "----\n";
            } else {
                wiki += format_inline(tr) + "\n";
            }
        }

        if (in_code) wiki += "</syntaxhighlight>\n";
        return wiki;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string wiki = to_mediawiki(markdown, doc_title);
        out.write(wiki.data(), static_cast<std::streamsize>(wiki.size()));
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
                out += "'''";
                bold = !bold;
                ++i;
                continue;
            }
            if (sv[i] == '`') {
                out += code ? "</code>" : "<code>";
                code = !code;
                continue;
            }
            out.push_back(sv[i]);
        }
        if (code) out += "</code>";
        if (bold) out += "'''";
        return out;
    }

    [[nodiscard]] static std::optional<std::string_view> parse_ordered_item(std::string_view line) noexcept {
        size_t i = 0;
        while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) ++i;
        if (i == 0 || i + 1 >= line.size() || line[i] != '.' || line[i + 1] != ' ') return std::nullopt;
        return trim(line.substr(i + 2));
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
