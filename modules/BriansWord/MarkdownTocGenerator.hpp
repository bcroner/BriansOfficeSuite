#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

struct TocHeading {
    uint8_t level{1}; // 1 = #, 2 = ##, 3 = ###
    std::string title;
    std::string anchor;
    size_t line_number{1};
};

class MarkdownTocGenerator {
public:
    [[nodiscard]] static std::vector<TocHeading> extract_headings(std::string_view markdown) {
        std::vector<TocHeading> headings;
        bool in_fence = false;
        size_t line_num = 0;
        size_t pos = 0;

        while (pos <= markdown.size()) {
            const size_t nl = markdown.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos)
                ? markdown.substr(pos)
                : markdown.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            ++line_num;

            const std::string_view trimmed = ltrim(line);
            if (trimmed.starts_with("```")) {
                in_fence = !in_fence;
            } else if (!in_fence && !trimmed.empty() && trimmed.front() == '#') {
                uint8_t lvl = 0;
                while (lvl < trimmed.size() && lvl < 6 && trimmed[lvl] == '#') {
                    ++lvl;
                }
                if (lvl >= 1 && lvl <= 3 && lvl < trimmed.size() && trimmed[lvl] == ' ') {
                    std::string_view title = rtrim(ltrim(trimmed.substr(lvl + 1)));
                    if (!title.empty() && title != "Table of Contents") {
                        headings.push_back(TocHeading{
                            lvl,
                            std::string(title),
                            slugify(title),
                            line_num
                        });
                    }
                }
            }

            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        return headings;
    }

    [[nodiscard]] static std::string build_toc_markdown(std::string_view markdown) {
        const auto headings = extract_headings(markdown);
        if (headings.empty()) return {};

        std::string out = "## Table of Contents\n\n";
        for (const auto& h : headings) {
            const size_t indent_spaces = (h.level > 1) ? static_cast<size_t>(h.level - 1) * 2 : 0;
            out.append(indent_spaces, ' ');
            out += "- [" + h.title + "](#" + h.anchor + ")\n";
        }
        out += "\n";
        return out;
    }

private:
    [[nodiscard]] static std::string slugify(std::string_view title) {
        std::string slug;
        slug.reserve(title.size());
        bool prev_dash = false;
        for (unsigned char ch : title) {
            if (std::isalnum(ch)) {
                slug.push_back(static_cast<char>(std::tolower(ch)));
                prev_dash = false;
            } else if ((ch == ' ' || ch == '-' || ch == '_') && !prev_dash && !slug.empty()) {
                slug.push_back('-');
                prev_dash = true;
            }
        }
        if (!slug.empty() && slug.back() == '-') slug.pop_back();
        return slug;
    }

    [[nodiscard]] static std::string_view ltrim(std::string_view sv) noexcept {
        while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
        return sv;
    }

    [[nodiscard]] static std::string_view rtrim(std::string_view sv) noexcept {
        while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
        return sv;
    }
};

} // namespace bos::word
