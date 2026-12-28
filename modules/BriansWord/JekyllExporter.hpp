#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class JekyllExporter {
public:
    [[nodiscard]] static std::string to_jekyll(std::string_view markdown,
                                               std::string_view post_title = "BriansWord Post",
                                               std::string_view layout = "post",
                                               std::string_view post_date = "2026-12-27 16:37:00 -0800") {
        std::string jek;
        jek.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(post_title);
        const std::string_view lay_tr = trim(layout).empty() ? std::string_view("post") : trim(layout);
        const std::string_view date_tr = trim(post_date).empty() ? std::string_view("2026-12-27 16:37:00 -0800") : trim(post_date);

        jek += "---\n";
        jek += "layout: " + std::string(lay_tr) + "\n";
        jek += "title: \"" + escape_yaml(title_tr.empty() ? std::string_view("BriansWord Post") : title_tr) + "\"\n";
        jek += "date: " + std::string(date_tr) + "\n";
        jek += "---\n\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (!in_code) {
                    const std::string_view lang = trim(tr.substr(3));
                    if (lang.empty()) {
                        jek += "{% highlight text %}\n";
                    } else {
                        jek += "{% highlight " + std::string(lang) + " %}\n";
                    }
                    in_code = true;
                } else {
                    jek += "{% endhighlight %}\n\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                jek.append(raw);
                jek.push_back('\n');
                continue;
            }

            jek.append(raw);
            jek.push_back('\n');
        }

        if (in_code) jek += "{% endhighlight %}\n";
        return jek;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view post_title = "BriansWord Post",
                            std::string_view layout = "post",
                            std::string_view post_date = "2026-12-27 16:37:00 -0800") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string jek = to_jekyll(markdown, post_title, layout, post_date);
        out.write(jek.data(), static_cast<std::streamsize>(jek.size()));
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
