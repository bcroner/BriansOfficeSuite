#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class ManPageExporter {
public:
    [[nodiscard]] static std::string to_manpage(std::string_view markdown,
                                                std::string_view page_title = "BRIANSWORD",
                                                std::string_view section = "1") {
        std::string man;
        man.reserve(markdown.size() * 2 + 256);

        std::string upper_title(trim(page_title));
        if (upper_title.empty()) upper_title = "BRIANSWORD";
        std::transform(upper_title.begin(), upper_title.end(), upper_title.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });

        const std::string_view sec = trim(section).empty() ? std::string_view("1") : trim(section);
        man += ".TH \"" + escape_troff(upper_title) + "\" \"" + std::string(sec) + "\" \"2026\" \"BriansOfficeSuite\" \"User Manuals\"\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;
        size_t list_idx = 0;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                list_idx = 0;
                if (!in_code) {
                    man += ".PP\n.nf\n";
                    in_code = true;
                } else {
                    man += ".fi\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                man += escape_troff(raw) + "\n";
                continue;
            }

            if (tr.empty()) {
                list_idx = 0;
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                ++list_idx;
                man += ".IP \"" + std::to_string(list_idx) + ".\" 4\n" + format_inline(*item) + "\n";
                continue;
            }

            list_idx = 0;

            if (tr.starts_with("### ")) {
                man += ".SS \"" + escape_troff(trim(tr.substr(4))) + "\"\n";
            } else if (tr.starts_with("## ")) {
                std::string sec_name(trim(tr.substr(3)));
                std::transform(sec_name.begin(), sec_name.end(), sec_name.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
                man += ".SH " + escape_troff(sec_name) + "\n";
            } else if (tr.starts_with("# ")) {
                std::string sec_name(trim(tr.substr(2)));
                std::transform(sec_name.begin(), sec_name.end(), sec_name.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
                man += ".SH " + escape_troff(sec_name) + "\n";
            } else if (tr.starts_with("> ")) {
                man += ".RS 4\n" + format_inline(trim(tr.substr(2))) + "\n.RE\n";
            } else if (tr == "---") {
                man += ".bp\n";
            } else {
                man += ".PP\n" + format_inline(tr) + "\n";
            }
        }

        if (in_code) man += ".fi\n";
        return man;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view page_title = "BRIANSWORD",
                            std::string_view section = "1") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string man = to_manpage(markdown, page_title, section);
        out.write(man.data(), static_cast<std::streamsize>(man.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string format_inline(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 32);
        bool bold = false;
        bool code = false;

        for (size_t i = 0; i < sv.size(); ++i) {
            if (!code && i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                out += bold ? "\\fR" : "\\fB";
                bold = !bold;
                ++i;
                continue;
            }
            if (sv[i] == '`') {
                out += code ? "\\fR" : "\\fC";
                code = !code;
                continue;
            }
            if (sv[i] == '\\') {
                out += "\\\\";
            } else {
                out.push_back(sv[i]);
            }
        }
        if (code || bold) out += "\\fR";
        return out;
    }

    [[nodiscard]] static std::string escape_troff(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 8);
        for (char ch : sv) {
            if (ch == '\\') out += "\\\\";
            else out.push_back(ch);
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
