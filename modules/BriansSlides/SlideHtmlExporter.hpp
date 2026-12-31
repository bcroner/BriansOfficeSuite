#pragma once
#include "SlideDeck.hpp"
#include "SlideScene.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bos::slides {

class SlideHtmlExporter {
public:
    // One self-contained page: every slide is an SVG drawing of the same scene the app shows
    [[nodiscard]] static std::string to_html5_slideshow(
        const SlideDeckDocument& deck,
        const std::unordered_map<size_t, std::string>& speaker_notes,
        const std::vector<SlideStyle>& styles) {
        std::string html = "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n"
                           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n<title>" +
                           escape_html(deck.slides().empty() ? "BriansSlides" : deck.slides()[0].title) +
                           "</title>\n<style>\n"
                           "body{margin:0;background:#020617;color:#e2e8f0;font-family:Helvetica,Arial,sans-serif;display:flex;flex-direction:column;height:100vh;overflow:hidden}\n"
                           ".slide{display:none;flex:1;min-height:0;flex-direction:column}\n.slide.active{display:flex}\n"
                           ".slide svg{flex:1;min-height:0;width:100%}\n"
                           ".notes{display:none;padding:.75rem 2rem;background:#0f172a;white-space:pre-wrap}\nbody.show-notes .notes{display:block}\n"
                           ".hud{display:flex;gap:1rem;align-items:center;justify-content:center;padding:.5rem;background:#0f172a}\n"
                           "button{background:#38bdf8;color:#0f172a;border:0;border-radius:6px;padding:.4rem .9rem;font-weight:600;cursor:pointer}\n"
                           "</style>\n</head>\n<body>\n";
        for (size_t i = 0; i < deck.slides().size(); ++i) {
            const SlideStyle st = i < styles.size() ? styles[i] : SlideStyle{};
            html += std::string("<section class=\"slide") + (i == 0 ? " active" : "") + "\">\n" + to_svg(deck.slides()[i], st);
            if (const auto nit = speaker_notes.find(i); nit != speaker_notes.end() && !nit->second.empty()) {
                html += "<div class=\"notes\">" + escape_html(nit->second) + "</div>\n";
            }
            html += "</section>\n";
        }
        html += "<footer class=\"hud\"><button onclick=\"step(-1)\">Prev</button> <span id=\"counter\">1 / " + std::to_string(deck.slides().size()) +
                "</span> <button onclick=\"step(1)\">Next</button> <button onclick=\"document.body.classList.toggle('show-notes')\">Notes</button></footer>\n<script>\n"
                "let idx=0;const slides=document.querySelectorAll('.slide');\n"
                "function step(d){const n=idx+d;if(n<0||n>=slides.length)return;slides[idx].classList.remove('active');idx=n;slides[idx].classList.add('active');"
                "document.getElementById('counter').textContent=(idx+1)+' / '+slides.length;}\n"
                "document.addEventListener('keydown',e=>{if(['ArrowRight','PageDown',' '].includes(e.key))step(1);if(['ArrowLeft','PageUp'].includes(e.key))step(-1);"
                "if(e.key==='n')document.body.classList.toggle('show-notes');});\n"
                "</script>\n</body>\n</html>\n";
        return html;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            const SlideDeckDocument& deck,
                            const std::unordered_map<size_t, std::string>& speaker_notes,
                            const std::vector<SlideStyle>& styles) {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string html = to_html5_slideshow(deck, speaker_notes, styles);
        out.write(html.data(), static_cast<std::streamsize>(html.size()));
        return out.good();
    }

    [[nodiscard]] static std::string to_svg(const Slide& slide, const SlideStyle& st) {
        const auto num = [](float v) { char b[32]; std::snprintf(b, sizeof(b), "%.1f", static_cast<double>(v)); return std::string(b); };
        const auto rgb = [](uint32_t c) { char b[16]; std::snprintf(b, sizeof(b), "#%06x", c & 0xFFFFFFU); return std::string(b); };
        std::string s = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + num(st.width) + " " + num(st.height) + "\" font-family=\"Helvetica,Arial,sans-serif\">\n";
        for (const auto& p : SlideScene::build(slide, st, bos::core::FontMetrics::text_width)) {
            const std::string box = " x=\"" + num(p.x) + "\" y=\"" + num(p.y) + "\" width=\"" + num(p.w) + "\" height=\"" + num(p.h) + "\"";
            switch (p.kind) {
                case SceneShape::Kind::FillRect: s += "<rect" + box + " fill=\"" + rgb(p.argb) + "\"/>\n"; break;
                case SceneShape::Kind::StrokeRect: s += "<rect" + box + " fill=\"none\" stroke=\"" + rgb(p.argb) + "\" stroke-width=\"" + num(p.size) + "\"/>\n"; break;
                case SceneShape::Kind::Line: s += "<line x1=\"" + num(p.x) + "\" y1=\"" + num(p.y) + "\" x2=\"" + num(p.w) + "\" y2=\"" + num(p.h) + "\" stroke=\"" + rgb(p.argb) + "\" stroke-width=\"" + num(p.size) + "\"/>\n"; break;
                case SceneShape::Kind::Polygon:
                    s += "<polygon fill=\"" + rgb(p.argb) + "\" points=\"";
                    for (const auto& v : p.points) s += num(v.x) + "," + num(v.y) + " ";
                    s += "\"/>\n";
                    break;
                case SceneShape::Kind::Text:
                    s += "<text x=\"" + num(p.x) + "\" y=\"" + num(p.y + p.size * 0.86f) + "\" font-size=\"" + num(p.size) + "\" fill=\"" + rgb(p.argb) + "\"" + (p.bold ? " font-weight=\"700\"" : "") + ">" + escape_html(p.text) + "</text>\n";
                    break;
            }
        }
        return s + "</svg>\n";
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
