#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class XhtmlBookExporter {
public:
    [[nodiscard]] static std::string to_xhtml(std::string_view markdown,
                                              std::string_view chapter_title = "Chapter 1") {
        std::string xhtml;
        xhtml.reserve(markdown.size() * 2 + 768);

        xhtml += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
        xhtml += "<!DOCTYPE html>\n";
        xhtml += "<html xmlns=\"http://w3.org\" xmlns:epub=\"http://idpf.org\" xml:lang=\"en\">\n";
        xhtml += "<head>\n";
        xhtml += "  <meta charset=\"UTF-8\" />\n";
        xhtml += "  <title>" + escape_xml(chapter_title) + "</title>\n";
        xhtml += "  <style type=\"text/css\">\n";
        xhtml += "    body{font-family:Georgia,'Times New Roman',serif;line-height:1.65;margin:2em auto;max-width:38em;color:#111827;}\n";
        xhtml += "    h1,h2,h3{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;color:#0f172a;}\n";
        xhtml += "    blockquote{border-left:3px solid #64748b;margin:1em 0;padding-left:1em;font-style:italic;color:#334155;}\n";
        xhtml += "    pre{background:#f1f5f9;padding:0.85em;border-radius:4px;overflow-x:auto;}\n";
        xhtml += "    code{font-family:'Courier New',monospace;font-size:0.92em;}\n";
        xhtml += "    hr{border:0;border-top:1px solid #cbd5e1;margin:2em 0;page-break-after:always;}\n";
        xhtml += "  </style>\n";
        xhtml += "</head>\n";
        xhtml += "<body>\n";
        xhtml += "<section epub:type=\"chapter\">\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;
        bool in_ol = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (in_ol) {
                    xhtml += "</ol>\n";
                    in_ol = false;
                }
                if (!in_code) {
                    xhtml += "<pre><code>";
                    in_code = true;
                } else {
                    xhtml += "</code></pre>\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                xhtml += escape_xml(raw) + "\n";
                continue;
            }

            if (tr.empty()) {
                if (in_ol) {
                    xhtml += "</ol>\n";
                    in_ol = false;
                }
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                if (!in_ol) {
                    xhtml += "<ol>\n";
                    in_ol = true;
                }
                xhtml += "  <li>" + format_inline(*item) + "</li>\n";
                continue;
            }

            if (in_ol) {
                xhtml += "</ol>\n";
                in_ol = false;
            }

            if (tr.starts_with("### ")) {
                xhtml += "<h3>" + format_inline(trim(tr.substr(4))) + "</h3>\n";
            } else if (tr.starts_with("## ")) {
                xhtml += "<h2>" + format_inline(trim(tr.substr(3))) + "</h2>\n";
            } else if (tr.starts_with("# ")) {
                xhtml += "<h1>" + format_inline(trim(tr.substr(2))) + "</h1>\n";
            } else if (tr.starts_with("> ")) {
                xhtml += "<blockquote><p>" + format_inline(trim(tr.substr(2))) + "</p></blockquote>\n";
            } else if (tr == "---") {
                xhtml += "<hr />\n";
            } else {
                xhtml += "<p>" + format_inline(tr) + "</p>\n";
            }
        }

        if (in_code) xhtml += "</code></pre>\n";
        if (in_ol) xhtml += "</ol>\n";
        xhtml += "</section>\n";
        xhtml += "</body>\n";
        xhtml += "</html>\n";
        return xhtml;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view chapter_title = "Chapter 1") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string xhtml = to_xhtml(markdown, chapter_title);
        out.write(xhtml.data(), static_cast<std::streamsize>(xhtml.size()));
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
                out += bold ? "</strong>" : "<strong>";
                bold = !bold;
                ++i;
                continue;
            }
            if (sv[i] == '`') {
                out += code ? "</code>" : "<code>";
                code = !code;
                continue;
            }
            append_escaped_char(out, sv[i]);
        }
        if (code) out += "</code>";
        if (bold) out += "</strong>";
        return out;
    }

    [[nodiscard]] static std::string escape_xml(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 16);
        for (char ch : sv) append_escaped_char(out, ch);
        return out;
    }

    static void append_escaped_char(std::string& out, char ch) {
        switch (ch) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default:   out.push_back(ch); break;
        }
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
