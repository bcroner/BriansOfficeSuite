#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class HtmlExporter {
public:
    [[nodiscard]] static std::string to_html5(std::string_view markdown,
                                              std::string_view doc_title = "BriansWord Document") {
        std::string html;
        html.reserve(markdown.size() * 2 + 1024);

        html += "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n";
        html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n";
        html += "<title>" + escape_html(doc_title) + "</title>\n";
        html += "<style>\n"
                "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;"
                "max-width:860px;margin:2.5rem auto;padding:0 1.5rem;line-height:1.65;color:#0f172a;background:#ffffff;}\n"
                "h1,h2,h3{color:#1e1b4b;margin-top:1.6rem;margin-bottom:0.6rem;}\n"
                "h1{border-bottom:2px solid #e2e8f0;padding-bottom:0.35rem;}\n"
                "table{border-collapse:collapse;width:100%;margin:1.25rem 0;font-size:0.95rem;}\n"
                "th,td{border:1px solid #cbd5e1;padding:0.55rem 0.8rem;text-align:left;}\n"
                "th{background:#f1f5f9;font-weight:600;color:#1e293b;}\n"
                "tr:nth-child(even) td{background:#f8fafc;}\n"
                "pre{background:#0f172a;color:#f8fafc;padding:1rem;border-radius:8px;overflow-x:auto;}\n"
                "code{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:0.9em;}\n"
                "blockquote{border-left:4px solid #38bdf8;margin:1rem 0;padding:0.4rem 1rem;background:#f8fafc;color:#334155;font-style:italic;}\nol{margin:0.8rem 0 0.8rem 1.5rem;padding-left:1rem;}\n</style>\n</head>\n<body>\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;
        bool in_table = false;
        bool in_ol = false;

        auto close_blocks = [&]() {
            if (in_table) {
                html += "</tbody>\n</table>\n";
                in_table = false;
            }
            if (in_ol) {
                html += "</ol>\n";
                in_ol = false;
            }
        };

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                close_blocks();
                if (!in_code) {
                    html += "<pre><code>";
                    in_code = true;
                } else {
                    html += "</code></pre>\n";
                    in_code = false;
                }
                continue;
            }
            if (in_code) {
                html += escape_html(raw) + "\n";
                continue;
            }

            if (tr.starts_with("|") && tr.ends_with("|") && tr.size() >= 2) {
                if (is_separator_row(tr)) continue;
                const auto cells = split_table_cells(tr);
                if (!in_table) {
                    html += "<table>\n<thead>\n<tr>";
                    for (const auto& c : cells) html += "<th>" + escape_html(c) + "</th>";
                    html += "</tr>\n</thead>\n<tbody>\n";
                    in_table = true;
                } else {
                    html += "<tr>";
                    for (const auto& c : cells) html += "<td>" + escape_html(c) + "</td>";
                    html += "</tr>\n";
                }
                continue;
            }

            close_blocks();
            if (tr.empty()) continue;

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                if (!in_ol) {
                    html += "<ol>\n";
                    in_ol = true;
                }
                html += "<li>" + escape_html(*item) + "</li>\n";
            } else {
                if (in_ol) {
                    html += "</ol>\n";
                    in_ol = false;
                }
                if (tr.starts_with("### ")) {
                    html += "<h3>" + escape_html(trim(tr.substr(4))) + "</h3>\n";
                } else if (tr.starts_with("## ")) {
                    html += "<h2>" + escape_html(trim(tr.substr(3))) + "</h2>\n";
                } else if (tr.starts_with("# ")) {
                    html += "<h1>" + escape_html(trim(tr.substr(2))) + "</h1>\n";
                } else if (tr.starts_with("> ")) {
                    html += "<blockquote>" + escape_html(trim(tr.substr(2))) + "</blockquote>\n";
                } else {
                    html += "<p>" + escape_html(tr) + "</p>\n";
                }
            }
        }

        close_blocks();
        if (in_code) html += "</code></pre>\n";
        html += "</body>\n</html>\n";
        return html;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string html = to_html5(markdown, doc_title);
        out.write(html.data(), static_cast<std::streamsize>(html.size()));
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

    [[nodiscard]] static bool is_separator_row(std::string_view row) noexcept {
        for (char ch : row) {
            if (ch != '|' && ch != '-' && ch != ':' && ch != ' ' && ch != '\t') return false;
        }
        return row.find('-') != std::string_view::npos;
    }

    [[nodiscard]] static std::vector<std::string_view> split_table_cells(std::string_view row) {
        if (!row.empty() && row.front() == '|') row.remove_prefix(1);
        if (!row.empty() && row.back() == '|') row.remove_suffix(1);
        std::vector<std::string_view> cells;
        size_t pos = 0;
        while (pos <= row.size()) {
            const size_t bar = row.find('|', pos);
            std::string_view cell = (bar == std::string_view::npos) ? row.substr(pos) : row.substr(pos, bar - pos);
            cells.push_back(trim(cell));
            if (bar == std::string_view::npos) break;
            pos = bar + 1;
        }
        return cells;
    }

    [[nodiscard]] static std::string escape_html(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (char ch : sv) {
            switch (ch) {
                case '&':  out += "&amp;"; break;
                case '<':  out += "&lt;"; break;
                case '>':  out += "&gt;"; break;
                case '"':  out += "&quot;"; break;
                default:   out.push_back(ch); break;
            }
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
