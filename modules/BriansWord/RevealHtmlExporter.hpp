#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class RevealHtmlExporter {
public:
    [[nodiscard]] static std::string to_reveal_html(std::string_view markdown,
                                                    std::string_view deck_title = "BriansWord Slide Deck") {
        std::vector<std::string> slides;
        std::string cur_slide;
        bool in_code = false;
        bool in_ol = false;

        auto flush_slide = [&]() {
            if (in_code) { cur_slide += "</code></pre>\n"; in_code = false; }
            if (in_ol) { cur_slide += "</ol>\n"; in_ol = false; }
            if (!trim(cur_slide).empty()) slides.push_back(std::move(cur_slide));
            cur_slide.clear();
        };

        const auto lines = split_lines(markdown);
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (in_ol) { cur_slide += "</ol>\n"; in_ol = false; }
                if (!in_code) { cur_slide += "<pre><code>"; in_code = true; }
                else { cur_slide += "</code></pre>\n"; in_code = false; }
                continue;
            }
            if (in_code) { cur_slide += escape_html(raw) + "\n"; continue; }
            if (tr == "---") { flush_slide(); continue; }
            if (tr.empty()) {
                if (in_ol) { cur_slide += "</ol>\n"; in_ol = false; }
                continue;
            }
            if ((tr.starts_with("# ") || tr.starts_with("## ")) && !trim(cur_slide).empty()) {
                flush_slide();
            }
            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                if (!in_ol) { cur_slide += "<ol>\n"; in_ol = true; }
                cur_slide += "  <li>" + format_inline(*item) + "</li>\n";
                continue;
            }
            if (in_ol) { cur_slide += "</ol>\n"; in_ol = false; }

            if (tr.starts_with("### ")) cur_slide += "<h3>" + format_inline(trim(tr.substr(4))) + "</h3>\n";
            else if (tr.starts_with("## ")) cur_slide += "<h2>" + format_inline(trim(tr.substr(3))) + "</h2>\n";
            else if (tr.starts_with("# ")) cur_slide += "<h1>" + format_inline(trim(tr.substr(2))) + "</h1>\n";
            else if (tr.starts_with("> ")) cur_slide += "<blockquote><p>" + format_inline(trim(tr.substr(2))) + "</p></blockquote>\n";
            else cur_slide += "<p>" + format_inline(tr) + "</p>\n";
        }
        flush_slide();
        if (slides.empty()) slides.push_back("<h1>" + escape_html(deck_title) + "</h1>\n");
        std::string html;
        html.reserve(markdown.size() * 2 + 2048);
        html += "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\" />\n";
        html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\" />\n";
        html += "<title>" + escape_html(deck_title) + "</title>\n<style>\n";
        html += "*{box-sizing:border-box;}body{margin:0;background:#090d16;color:#f1f5f9;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;overflow:hidden;}\n";
        html += ".reveal{width:100vw;height:100vh;display:flex;align-items:center;justify-content:center;padding:4vw;}\n";
        html += ".slides{width:100%;max-width:68rem;}.slides section{display:none;}.slides section.present{display:block;}\n";
        html += "h1{font-size:3rem;color:#38bdf8;margin:0 0 1rem;}h2{font-size:2.2rem;color:#7dd3fc;margin:0 0 1rem;}h3{font-size:1.5rem;color:#cbd5e1;}\n";
        html += "p,li{font-size:1.35rem;line-height:1.6;}blockquote{border-left:4px solid #38bdf8;padding-left:1.2rem;color:#94a3b8;font-style:italic;}\n";
        html += "pre{background:#0f172a;border:1px solid #1e293b;padding:1rem;border-radius:8px;font-size:1.05rem;}\n";
        html += ".hud{position:fixed;right:1.5rem;bottom:1.2rem;font-size:0.95rem;color:#94a3b8;}\n";
        html += ".bar{position:fixed;left:0;bottom:0;height:4px;background:#38bdf8;transition:width .2s ease;}\n";
        html += "</style>\n</head>\n<body>\n<div class=\"reveal\"><div class=\"slides\">\n";
        for (size_t s = 0; s < slides.size(); ++s) {
            html += "<section" + std::string(s == 0 ? " class=\"present\"" : "") + ">\n" + slides[s] + "</section>\n";
        }
        html += "</div></div>\n<div class=\"hud\" id=\"hud\">1 / " + std::to_string(slides.size()) + "</div>\n";
        html += "<div class=\"bar\" id=\"bar\" style=\"width:" + std::to_string(100 / slides.size()) + "%\"></div>\n";
        html += "<script>const ss=[...document.querySelectorAll('.slides section')];let idx=0;";
        html += "function show(n){idx=Math.max(0,Math.min(ss.length-1,n));ss.forEach((s,i)=>s.classList.toggle('present',i===idx));";
        html += "document.getElementById('hud').textContent=(idx+1)+' / '+ss.length;document.getElementById('bar').style.width=((idx+1)*100/ss.length)+'%';}";
        html += "document.addEventListener('keydown',e=>{if(e.key==='ArrowRight'||e.key===' ')show(idx+1);if(e.key==='ArrowLeft')show(idx-1);});</script>\n";
        html += "</body>\n</html>\n";
        return html;
    }

    static bool export_file(const std::filesystem::path& output_path, std::string_view markdown, std::string_view deck_title = "BriansWord Slide Deck") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string html = to_reveal_html(markdown, deck_title);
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
