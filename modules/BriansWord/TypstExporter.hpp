#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class TypstExporter {
public:
    [[nodiscard]] static std::string to_typst(std::string_view markdown,
                                              std::string_view doc_title = "BriansWord Document") {
        std::string typ;
        typ.reserve(markdown.size() * 2 + 256);

        const std::string_view title_tr = trim(doc_title);
        if (!title_tr.empty()) {
            typ += "#set document(title: \"" + escape_string(title_tr) + "\")\n";
        }
        typ += "#set page(paper: \"us-letter\", margin: 1in)\n";
        typ += "#set text(size: 11pt)\n";
        if (!title_tr.empty()) {
            typ += "#align(center)[#text(size: 18pt, weight: \"bold\")[" + escape_markup(title_tr) + "]]\n\n";
        }

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (!in_code) {
                    const std::string_view lang = trim(tr.substr(3));
                    typ += "```" + std::string(lang) + "\n";
                    in_code = true;
                } else {
                    typ += "```\n\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                typ.append(raw);
                typ.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                typ.push_back('\n');
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                typ += "+ " + format_inline(*item) + "\n";
                continue;
            }

            if (tr.starts_with("### ")) {
                typ += "=== " + format_inline(trim(tr.substr(4))) + "\n";
            } else if (tr.starts_with("## ")) {
                typ += "== " + format_inline(trim(tr.substr(3))) + "\n";
            } else if (tr.starts_with("# ")) {
                typ += "= " + format_inline(trim(tr.substr(2))) + "\n";
            } else if (tr.starts_with("> ")) {
                typ += "#quote(block: true)[" + format_inline(trim(tr.substr(2))) + "]\n";
            } else if (tr == "---") {
                typ += "#pagebreak()\n";
            } else {
                typ += format_inline(tr) + "\n";
            }
        }

        if (in_code) typ += "```\n";
        return typ;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string typ = to_typst(markdown, doc_title);
        out.write(typ.data(), static_cast<std::streamsize>(typ.size()));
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
                out.push_back('`');
                code = !code;
                continue;
            }
            if (!code && (sv[i] == '#' || sv[i] == '@')) {
                out.push_back('\\');
            }
            out.push_back(sv[i]);
        }
        if (code) out.push_back('`');
        if (bold) out.push_back('*');
        return out;
    }

    [[nodiscard]] static std::string escape_string(std::string_view sv) {
        std::string out;
        for (char ch : sv) {
            if (ch == '\\' || ch == '"') out.push_back('\\');
            out.push_back(ch);
        }
        return out;
    }

    [[nodiscard]] static std::string escape_markup(std::string_view sv) {
        std::string out;
        for (char ch : sv) {
            if (ch == '#' || ch == '[' || ch == ']' || ch == '@') out.push_back('\\');
            out.push_back(ch);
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
