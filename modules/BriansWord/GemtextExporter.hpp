#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class GemtextExporter {
public:
    [[nodiscard]] static std::string to_gemtext(std::string_view markdown,
                                                std::string_view doc_title = "BriansWord Capsule") {
        std::string gmi;
        gmi.reserve(markdown.size() * 2 + 128);

        const std::string_view title_tr = trim(doc_title);
        if (!title_tr.empty()) {
            gmi += "# " + std::string(title_tr) + "\n\n";
        }

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                gmi += "```\n";
                in_code = !in_code;
                if (!in_code) gmi.push_back('\n');
                continue;
            }

            if (in_code) {
                gmi.append(raw);
                gmi.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                gmi.push_back('\n');
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                gmi += "* " + strip_inline_markers(*item) + "\n";
                continue;
            }

            if (tr.starts_with("- ") || tr.starts_with("* ")) {
                gmi += "* " + strip_inline_markers(trim(tr.substr(2))) + "\n";
                continue;
            }

            if (const auto link = parse_markdown_link_line(tr); link.has_value()) {
                gmi += "=> " + link->first + " " + link->second + "\n";
                continue;
            }

            if (tr.starts_with("### ")) {
                gmi += "### " + strip_inline_markers(trim(tr.substr(4))) + "\n";
            } else if (tr.starts_with("## ")) {
                gmi += "## " + strip_inline_markers(trim(tr.substr(3))) + "\n";
            } else if (tr.starts_with("# ")) {
                gmi += "## " + strip_inline_markers(trim(tr.substr(2))) + "\n";
            } else if (tr.starts_with("> ")) {
                gmi += "> " + strip_inline_markers(trim(tr.substr(2))) + "\n";
            } else if (tr == "---") {
                gmi += "\n";
            } else {
                gmi += strip_inline_markers(tr) + "\n";
            }
        }

        if (in_code) gmi += "```\n";
        return gmi;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Capsule") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string gmi = to_gemtext(markdown, doc_title);
        out.write(gmi.data(), static_cast<std::streamsize>(gmi.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::optional<std::pair<std::string, std::string>> parse_markdown_link_line(std::string_view line) {
        if (line.size() < 5 || line.front() != '[' || line.back() != ')') return std::nullopt;
        const size_t mid = line.find("](");
        if (mid == std::string_view::npos) return std::nullopt;
        const std::string_view label = trim(line.substr(1, mid - 1));
        const std::string_view url = trim(line.substr(mid + 2, line.size() - mid - 3));
        if (url.empty()) return std::nullopt;
        return std::make_pair(std::string(url), std::string(label.empty() ? url : label));
    }

    [[nodiscard]] static std::string strip_inline_markers(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (size_t i = 0; i < sv.size(); ++i) {
            if (i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                ++i;
                continue;
            }
            if (sv[i] == '`') continue;
            out.push_back(sv[i]);
        }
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
