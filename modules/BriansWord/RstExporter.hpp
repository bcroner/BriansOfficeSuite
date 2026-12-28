#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class RstExporter {
public:
    [[nodiscard]] static std::string to_rst(std::string_view markdown,
                                            std::string_view doc_title = "BriansWord Document") {
        std::string rst;
        rst.reserve(markdown.size() * 2 + 256);

        const std::string title_str(trim(doc_title));
        const std::string overline(title_str.size(), '=');
        rst += overline + "\n" + title_str + "\n" + overline + "\n\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (!in_code) {
                    const std::string_view lang = trim(tr.substr(3));
                    rst += ".. code-block:: " + (lang.empty() ? std::string("text") : std::string(lang)) + "\n\n";
                    in_code = true;
                } else {
                    rst.push_back('\n');
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                rst += "   " + std::string(raw) + "\n";
                continue;
            }

            if (tr.empty()) {
                rst.push_back('\n');
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                rst += "#. " + std::string(*item) + "\n";
                continue;
            }

            if (tr.starts_with("### ")) {
                const std::string h(trim(tr.substr(4)));
                rst += h + "\n" + std::string(h.size(), '~') + "\n\n";
            } else if (tr.starts_with("## ")) {
                const std::string h(trim(tr.substr(3)));
                rst += h + "\n" + std::string(h.size(), '-') + "\n\n";
            } else if (tr.starts_with("# ")) {
                const std::string h(trim(tr.substr(2)));
                rst += h + "\n" + std::string(h.size(), '=') + "\n\n";
            } else if (tr.starts_with("> ")) {
                rst += "   " + std::string(trim(tr.substr(2))) + "\n\n";
            } else if (tr == "---") {
                rst += "----\n\n";
            } else {
                rst.append(tr);
                rst.push_back('\n');
            }
        }

        return rst;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string rst = to_rst(markdown, doc_title);
        out.write(rst.data(), static_cast<std::streamsize>(rst.size()));
        return out.good();
    }

private:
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
