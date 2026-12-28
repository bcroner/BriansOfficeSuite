#pragma once
#include "WordPageLayout.hpp"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class ReaderHtmlExporter {
public:
    [[nodiscard]] static std::string to_reader_html(std::string_view markdown,
                                                    std::string_view doc_title = "BriansWord Reader") {
        const auto stats = WordLayoutEngine::compute_stats(markdown);
        const auto lines = split_lines(markdown);

        std::string toc_html;
        std::string body_html;
        body_html.reserve(markdown.size() * 2 + 512);

        bool in_code = false;
        bool in_ol = false;
        size_t heading_id = 0;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (in_ol) { body_html += "</ol>\n"; in_ol = false; }
                if (!in_code) { body_html += "<pre><code>"; in_code = true; }
                else { body_html += "</code></pre>\n"; in_code = false; }
                continue;
            }
            if (in_code) { body_html += escape_html(raw) + "\n"; continue; }
            if (tr.empty()) {
                if (in_ol) { body_html += "</ol>\n"; in_ol = false; }
                continue;
            }
            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                if (!in_ol) { body_html += "<ol>\n"; in_ol = true; }
                body_html += "  <li>" + format_inline(*item) + "</li>\n";
                continue;
            }
            if (in_ol) { body_html += "</ol>\n"; in_ol = false; }

            if (tr.starts_with("### ") || tr.starts_with("## ") || tr.starts_with("# ")) {
                int level = 1;
                std::string_view h_txt;
                if (tr.starts_with("### ")) { level = 3; h_txt = trim(tr.substr(4)); }
                else if (tr.starts_with("## ")) { level = 2; h_txt = trim(tr.substr(3)); }
                else { level = 1; h_txt = trim(tr.substr(2)); }

                ++heading_id;
                const std::string anchor = "sec-" + std::to_string(heading_id);
                const std::string tag = "h" + std::to_string(level);
                body_html += "<" + tag + " id=\"" + anchor + "\">" + format_inline(h_txt) + "</" + tag + ">\n";
                toc_html += "<li class=\"toc-l" + std::to_string(level) + "\"><a href=\"#" + anchor + "\">" + escape_html(h_txt) + "</a></li>\n";
            } else if (tr.starts_with("> ")) {
                body_html += "<blockquote><p>" + format_inline(trim(tr.substr(2))) + "</p></blockquote>\n";
            } else if (tr == "---") {
                body_html += "<hr />\n";
            } else {
                body_html += "<p>" + format_inline(tr) + "</p>\n";
            }
        }
        if (in_code) body_html += "</code></pre>\n";
        if (in_ol) body_html += "</ol>\n";
        std::string html;
        html.reserve(body_html.size() + toc_html.size() + 2048);
        html += "<!DOCTYPE html>\n<html lang=\"en\" data-theme=\"dark\">\n<head>\n";
        html += "<meta charset=\"UTF-8\" />\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\" />\n";
        html += "<title>" + escape_html(doc_title) + "</title>\n<style>\n";
        html += ":root[data-theme='dark']{--bg:#0b1120;--panel:#0f172a;--fg:#e2e8f0;--muted:#94a3b8;--accent:#38bdf8;--border:#1e293b;}\n";
        html += ":root[data-theme='light']{--bg:#f8fafc;--panel:#ffffff;--fg:#0f172a;--muted:#475569;--accent:#0284c7;--border:#cbd5e1;}\n";
        html += "*{box-sizing:border-box;}body{margin:0;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;background:var(--bg);color:var(--fg);line-height:1.7;}\n";
        html += ".layout{display:grid;grid-template-columns:260px 1fr;min-height:100vh;}\n";
        html += "aside{background:var(--panel);border-right:1px solid var(--border);padding:1.5rem;position:sticky;top:0;height:100vh;overflow-y:auto;}\n";
        html += "aside h2{font-size:0.85rem;text-transform:uppercase;letter-spacing:0.08em;color:var(--muted);margin-top:0;}\n";
        html += "aside ul{list-style:none;padding:0;margin:0;}aside li{margin:0.45rem 0;}aside a{color:var(--fg);text-decoration:none;font-size:0.92rem;}\n";
        html += ".toc-l2{padding-left:0.85rem;}.toc-l3{padding-left:1.7rem;}main{max-width:46rem;width:100%;margin:0 auto;padding:2.5rem 2rem 5rem;}\n";
        html += ".topbar{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--border);padding-bottom:1rem;margin-bottom:2rem;}\n";
        html += ".meta{font-size:0.88rem;color:var(--muted);}button{background:var(--panel);color:var(--fg);border:1px solid var(--border);padding:0.4rem 0.8rem;border-radius:6px;cursor:pointer;}\n";
        html += "blockquote{border-left:3px solid var(--accent);margin:1.2rem 0;padding:0.25rem 1rem;color:var(--muted);}\n";
        html += "pre{background:var(--panel);border:1px solid var(--border);padding:1rem;border-radius:8px;overflow-x:auto;}hr{border:0;border-top:1px solid var(--border);margin:2.5rem 0;}\n";
        html += "</style>\n</head>\n<body>\n<div class=\"layout\">\n<aside><h2>Contents</h2><ul>\n" + toc_html + "</ul></aside>\n";
        html += "<main>\n<div class=\"topbar\"><div><strong>" + escape_html(doc_title) + "</strong><div class=\"meta\">"
             + std::to_string(stats.word_count) + " words &middot; ~" + std::to_string(stats.reading_time_minutes) + " min read</div></div>"
             + "<button id=\"theme-btn\" type=\"button\">Toggle Theme</button></div>\n" + body_html + "</main>\n</div>\n";
        html += "<script>document.getElementById('theme-btn').addEventListener('click',function(){const r=document.documentElement;r.dataset.theme=r.dataset.theme==='dark'?'light':'dark';});</script>\n";
        html += "</body>\n</html>\n";
        return html;
    }

    static bool export_file(const std::filesystem::path& output_path, std::string_view markdown, std::string_view doc_title = "BriansWord Reader") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string html = to_reader_html(markdown, doc_title);
        out.write(html.data(), static_cast<std::streamsize>(html.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string format_inline(std::string_view sv) {
        std::string out;
        bool bold = false, code = false;
        for (size_t i = 0; i < sv.size(); ++i) {
            if (!code && i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') { out += bold ? "</strong>" : "<strong>"; bold = !bold; ++i; continue; }
            if (sv[i] == '`') { out += code ? "</code>" : "<code>"; code = !code; continue; }
            append_escaped_char(out, sv[i]);
        }
        if (code) out += "</code>";
        if (bold) out += "</strong>";
        return out;
    }

    [[nodiscard]] static std::string escape_html(std::string_view sv) {
        std::string out;
        for (char ch : sv) append_escaped_char(out, ch);
        return out;
    }

    static void append_escaped_char(std::string& out, char ch) {
        switch (ch) {
            case '&': out += "&amp;"; break; case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break; case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break; default: out.push_back(ch); break;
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
