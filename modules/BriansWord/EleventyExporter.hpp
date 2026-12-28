#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class EleventyExporter {
public:
    [[nodiscard]] static std::string to_eleventy(std::string_view markdown,
                                                 std::string_view page_title = "BriansWord Page",
                                                 std::string_view layout = "layouts/post.njk",
                                                 std::string_view post_date = "2026-12-27") {
        std::string elv;
        elv.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(page_title);
        const std::string_view lay_tr = trim(layout).empty() ? std::string_view("layouts/post.njk") : trim(layout);
        const std::string_view date_tr = trim(post_date).empty() ? std::string_view("2026-12-27") : trim(post_date);

        elv += "---\n";
        elv += "title: \"" + escape_yaml(title_tr.empty() ? std::string_view("BriansWord Page") : title_tr) + "\"\n";
        elv += "layout: " + std::string(lay_tr) + "\n";
        elv += "date: " + std::string(date_tr) + "\n";
        elv += "tags:\n  - docs\n";
        elv += "---\n\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                in_code = !in_code;
                elv.append(raw);
                elv.push_back('\n');
                if (!in_code) elv.push_back('\n');
                continue;
            }

            if (in_code) {
                elv.append(raw);
                elv.push_back('\n');
                continue;
            }

            if (tr.starts_with("> ")) {
                elv += "{% callout \"info\" %}\n" + std::string(trim(tr.substr(2))) + "\n{% endcallout %}\n\n";
            } else {
                elv.append(raw);
                elv.push_back('\n');
            }
        }

        return elv;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view page_title = "BriansWord Page",
                            std::string_view layout = "layouts/post.njk",
                            std::string_view post_date = "2026-12-27") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string elv = to_eleventy(markdown, page_title, layout, post_date);
        out.write(elv.data(), static_cast<std::streamsize>(elv.size()));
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
