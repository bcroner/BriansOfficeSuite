#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class MdxExporter {
public:
    [[nodiscard]] static std::string to_mdx(std::string_view markdown,
                                            std::string_view doc_title = "BriansWord Guide",
                                            int sidebar_position = 1) {
        std::string mdx;
        mdx.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(doc_title);
        mdx += "---\n";
        mdx += "title: \"" + escape_yaml(title_tr.empty() ? std::string_view("BriansWord Guide") : title_tr) + "\"\n";
        mdx += "sidebar_position: " + std::to_string(sidebar_position) + "\n";
        mdx += "---\n\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                in_code = !in_code;
                mdx.append(raw);
                mdx.push_back('\n');
                if (!in_code) mdx.push_back('\n');
                continue;
            }

            if (in_code) {
                mdx.append(raw);
                mdx.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                mdx.push_back('\n');
                continue;
            }

            if (tr.starts_with("> ")) {
                mdx += ":::note\n" + std::string(trim(tr.substr(2))) + "\n:::\n\n";
            } else {
                mdx.append(raw);
                mdx.push_back('\n');
            }
        }

        return mdx;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Guide",
                            int sidebar_position = 1) {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string mdx = to_mdx(markdown, doc_title, sidebar_position);
        out.write(mdx.data(), static_cast<std::streamsize>(mdx.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string escape_yaml(std::string_view sv) {
        std::string out;
        for (char ch : sv) {
            if (ch == '\\' || ch == '"') out.push_back('\\');
            out.push_back(ch);
        }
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
