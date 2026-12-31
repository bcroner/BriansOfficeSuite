#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bos::mail {

enum class PreviewLineKind : uint8_t {
    Paragraph = 0,
    Heading   = 1,
    Bullet    = 2,
    Quote     = 3
};

struct MailPreviewLine {
    PreviewLineKind kind{PreviewLineKind::Paragraph};
    std::string text;
};

class MailPreviewRenderer {
public:
    // Converts HTML or Markdown email body into structured, readable preview lines
    [[nodiscard]] static std::vector<MailPreviewLine> render_body(std::string_view raw_body) {
        std::string normalized = looks_like_html(raw_body)
            ? html_to_markdown_lines(raw_body)
            : std::string(raw_body);

        std::vector<MailPreviewLine> lines;
        size_t pos = 0;
        while (pos <= normalized.size()) {
            const size_t nl = normalized.find('\n', pos);
            std::string_view raw_line = (nl == std::string_view::npos)
                ? std::string_view(normalized).substr(pos)
                : std::string_view(normalized).substr(pos, nl - pos);

            lines.push_back(classify_markdown_line(raw_line));
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        return lines;
    }

private:
    [[nodiscard]] static bool looks_like_html(std::string_view sv) noexcept {
        // "a < b > c" and "Ann <ann@x.org>" are plain text; only real tags count
        for (const char* tag : {"<html", "<HTML", "<!DOCTYPE", "<!doctype", "<body", "<BODY", "<p>", "<P>", "<p ", "<br", "<BR",
                                "<div", "<DIV", "<h1", "<h2", "<h3", "<ul", "<li", "<table", "</"}) {
            if (sv.find(tag) != std::string_view::npos) return true;
        }
        return false;
    }

    [[nodiscard]] static std::string decode_entities(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (size_t i = 0; i < sv.size(); ++i) {
            if (sv[i] == '&') {
                std::string_view rem = sv.substr(i);
                if (rem.starts_with("&amp;"))  { out.push_back('&');  i += 4; continue; }
                if (rem.starts_with("&lt;"))   { out.push_back('<');  i += 3; continue; }
                if (rem.starts_with("&gt;"))   { out.push_back('>');  i += 3; continue; }
                if (rem.starts_with("&quot;")) { out.push_back('"');  i += 5; continue; }
                if (rem.starts_with("&nbsp;")) { out.push_back(' ');  i += 5; continue; }
                if (rem.starts_with("&apos;")) { out.push_back('\''); i += 5; continue; }
                if (rem.starts_with("&#39;"))  { out.push_back('\''); i += 4; continue; }
            }
            out.push_back(sv[i]);
        }
        return out;
    }

    [[nodiscard]] static std::string html_to_markdown_lines(std::string_view html) {
        std::string md;
        md.reserve(html.size());

        size_t i = 0;
        while (i < html.size()) {
            if (html[i] == '<') {
                const size_t close = html.find('>', i + 1);
                if (close == std::string_view::npos) {
                    md.push_back(html[i++]);
                    continue;
                }
                std::string tag(html.substr(i + 1, close - i - 1));
                std::transform(tag.begin(), tag.end(), tag.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                if (tag.starts_with("style") || tag.starts_with("script") || tag.starts_with("title")) {
                    const std::string name = tag.substr(0, tag.find_first_of(" \t\n>"));
                    size_t end = close;
                    while ((end = html.find("</", end)) != std::string_view::npos) {
                        std::string closing(html.substr(end + 2, name.size()));
                        std::transform(closing.begin(), closing.end(), closing.begin(),
                                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                        if (closing == name) break;
                        end += 2;
                    }
                    i = (end == std::string_view::npos) ? html.size() : end;
                    continue;
                }
                if (tag.starts_with("br") || tag == "/p" || tag == "/div" || tag == "/li" ||
                    tag == "/h1" || tag == "/h2" || tag == "/h3") {
                    if (!md.empty() && md.back() != '\n') md.push_back('\n');
                } else if (tag.starts_with("h1") || tag.starts_with("h2") || tag.starts_with("h3")) {
                    if (!md.empty() && md.back() != '\n') md.push_back('\n');
                    md += "# ";
                } else if (tag.starts_with("li")) {
                    if (!md.empty() && md.back() != '\n') md.push_back('\n');
                    md += "- ";
                } else if (tag.starts_with("blockquote")) {
                    if (!md.empty() && md.back() != '\n') md.push_back('\n');
                    md += "> ";
                }
                i = close + 1;
                continue;
            }
            if (html[i] != '\r') md.push_back(html[i]);
            ++i;
        }
        return decode_entities(md);
    }

    [[nodiscard]] static std::string strip_inline_markdown(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (size_t i = 0; i < sv.size(); ++i) {
            if (i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                ++i;
                continue;
            }
            if (sv[i] == '`') continue;
            out.push_back(sv[i]);
        }
        return out;
    }

    [[nodiscard]] static MailPreviewLine classify_markdown_line(std::string_view line) {
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r')) {
            line.remove_prefix(1);
        }
        if (line.starts_with("### ")) return {PreviewLineKind::Heading, strip_inline_markdown(line.substr(4))};
        if (line.starts_with("## "))  return {PreviewLineKind::Heading, strip_inline_markdown(line.substr(3))};
        if (line.starts_with("# "))   return {PreviewLineKind::Heading, strip_inline_markdown(line.substr(2))};
        if (line.starts_with("- ") || line.starts_with("* ")) {
            return {PreviewLineKind::Bullet, "  * " + strip_inline_markdown(line.substr(2))};
        }
        if (line.starts_with("> ")) {
            return {PreviewLineKind::Quote, "| " + strip_inline_markdown(line.substr(2))};
        }
        return {PreviewLineKind::Paragraph, strip_inline_markdown(line)};
    }
};

} // namespace bos::mail
