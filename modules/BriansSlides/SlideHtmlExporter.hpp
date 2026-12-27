#pragma once
#include "SlideDeck.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>

namespace bos::slides {

class SlideHtmlExporter {
public:
    [[nodiscard]] static std::string to_html5_slideshow(
        const SlideDeckDocument& deck,
        const std::unordered_map<size_t, std::string>& speaker_notes,
        std::string_view theme_name = "Dark Nebula") {
        std::string bg = "#0f172a", card = "#1e1b4b", text = "#f8fafc", accent = "#38bdf8";
        if (theme_name == "Solarized Light") {
            bg = "#fdf6e3"; card = "#eee8d5"; text = "#073642"; accent = "#268bd2";
        } else if (theme_name == "Blueprint") {
            bg = "#0a2540"; card = "#10375c"; text = "#e0f2fe"; accent = "#38bdf8";
        }

        std::string html;
        html.reserve(deck.slides().size() * 512 + 2048);
        html += "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n";
        html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n";
        html += "<title>BriansSlides Presentation</title>\n<style>\n";
        html += "body{margin:0;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;"
                "background:" + bg + ";color:" + text + ";display:flex;flex-direction:column;height:100vh;overflow:hidden;}\n";
        html += ".slide{display:none;flex:1;padding:4rem 6rem;box-sizing:border-box;flex-direction:column;justify-content:center;}\n";
        html += ".slide.active{display:flex;}\n";
        html += ".card{background:" + card + ";border:2px solid " + accent + ";border-radius:16px;padding:3rem;box-shadow:0 20px 45px rgba(0,0,0,0.35);}\n";
        html += "h1{margin:0 0 1.25rem 0;font-size:2.6rem;color:" + accent + ";}\n";
        html += ".el{font-size:1.35rem;line-height:1.6;margin:0.65rem 0;}\n";
        html += ".notes{margin-top:1.5rem;padding-top:1rem;border-top:1px dashed " + accent + ";font-size:0.95rem;opacity:0.85;}\n";
        html += ".hud{display:flex;justify-content:space-between;align-items:center;padding:0.75rem 2rem;background:rgba(0,0,0,0.28);font-size:0.95rem;}\n";
        html += "button{background:" + accent + ";color:#0f172a;border:none;border-radius:6px;padding:0.4rem 0.9rem;font-weight:600;cursor:pointer;}\n";
        html += "</style>\n</head>\n<body>\n";

        const auto& slides = deck.slides();
        for (size_t i = 0; i < slides.size(); ++i) {
            html += std::string("<section class=\"slide") + (i == 0 ? " active" : "") + "\">\n<div class=\"card\">\n";
            html += "<h1>" + escape_html(slides[i].title) + "</h1>\n";
            for (const auto& el : slides[i].elements) {
                html += "<div class=\"el\">" + escape_html(el.content) + "</div>\n";
            }
            if (const auto nit = speaker_notes.find(i); nit != speaker_notes.end() && !nit->second.empty()) {
                html += "<div class=\"notes\"><strong>Speaker Notes:</strong> " + escape_html(nit->second) + "</div>\n";
            }
            html += "</div>\n</section>\n";
        }

        html += "<footer class=\"hud\"><span>BriansSlides HTML5 Export (" + escape_html(theme_name) + ")</span>";
        html += "<div><button onclick=\"step(-1)\">Prev</button> <span id=\"counter\">1 / " + std::to_string(slides.size()) + "</span> <button onclick=\"step(1)\">Next</button></div></footer>\n";
        html += "<script>\n"
                "let idx=0;const slides=document.querySelectorAll('.slide');\n"
                "function show(n){if(!slides.length)return;slides[idx].classList.remove('active');idx=(n+slides.length)%slides.length;slides[idx].classList.add('active');document.getElementById('counter').textContent=(idx+1)+' / '+slides.length;}\n"
                "function step(d){show(idx+d);}\n"
                "document.addEventListener('keydown',e=>{if(e.key==='ArrowRight'||e.key===' ')step(1);if(e.key==='ArrowLeft')step(-1);});\n"
                "</script>\n</body>\n</html>\n";
        return html;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            const SlideDeckDocument& deck,
                            const std::unordered_map<size_t, std::string>& speaker_notes,
                            std::string_view theme_name = "Dark Nebula") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string html = to_html5_slideshow(deck, speaker_notes, theme_name);
        out.write(html.data(), static_cast<std::streamsize>(html.size()));
        return out.good();
    }

private:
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
};

} // namespace bos::slides
