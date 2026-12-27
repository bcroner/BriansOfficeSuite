#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

struct WordDocumentStats {
    size_t word_count{0};
    size_t char_count{0};
    size_t paragraph_count{0};
    size_t sentence_count{0};
    size_t reading_time_minutes{0};
    size_t reading_time_seconds{0};
};

enum class PageMarginPreset : uint8_t {
    Narrow = 0, // 0.5 in margins -> 88 cols
    Normal = 1, // 1.0 in margins -> 76 cols
    Wide   = 2  // 1.5 in margins -> 64 cols
};

struct PageLayoutConfig {
    bool word_wrap_enabled{true};
    PageMarginPreset margin_preset{PageMarginPreset::Normal};

    [[nodiscard]] size_t wrap_columns() const noexcept {
        if (!word_wrap_enabled) return 10000;
        switch (margin_preset) {
            case PageMarginPreset::Narrow: return 88;
            case PageMarginPreset::Wide:   return 64;
            case PageMarginPreset::Normal:
            default:                       return 76;
        }
    }

    [[nodiscard]] int32_t left_margin_px() const noexcept {
        switch (margin_preset) {
            case PageMarginPreset::Narrow: return 48;
            case PageMarginPreset::Wide:   return 120;
            case PageMarginPreset::Normal:
            default:                       return 84;
        }
    }
};

class WordLayoutEngine {
public:
        [[nodiscard]] static WordDocumentStats compute_stats(std::string_view text) noexcept {
        WordDocumentStats s{};
        s.char_count = text.size();

        bool in_word = false;
        bool in_sentence = false;
        for (size_t i = 0; i < text.size(); ++i) {
            const unsigned char ch = static_cast<unsigned char>(text[i]);
            if (std::isspace(ch)) {
                in_word = false;
            } else {
                if (!in_word) {
                    ++s.word_count;
                    in_word = true;
                }
                if (ch == '.' || ch == '!' || ch == '?') {
                    if (in_sentence) {
                        ++s.sentence_count;
                        in_sentence = false;
                    }
                } else if (std::isalnum(ch)) {
                    in_sentence = true;
                }
            }
        }
        if (in_sentence) ++s.sentence_count;

        size_t pos = 0;
        bool in_para = false;
        while (pos <= text.size()) {
            const size_t nl = text.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);

            if (line.empty() || line == "---") {
                in_para = false;
            } else if (!in_para) {
                ++s.paragraph_count;
                in_para = true;
            }
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }

        if (s.word_count > 0) {
            // 225 words per minute standard reading pace
            const size_t total_sec = (s.word_count * 60 + 112) / 225;
            s.reading_time_seconds = std::max<size_t>(1, total_sec);
            s.reading_time_minutes = std::max<size_t>(1, (s.word_count + 224) / 225);
        }
        return s;
    }

    [[nodiscard]] static std::vector<std::string> wrap_text(std::string_view text, size_t max_cols) {
        std::vector<std::string> out;
        if (max_cols == 0) max_cols = 76;

        size_t pos = 0;
        while (pos <= text.size()) {
            const size_t nl = text.find('\n', pos);
            std::string_view raw_line = (nl == std::string_view::npos)
                ? text.substr(pos)
                : text.substr(pos, nl - pos);
            if (!raw_line.empty() && raw_line.back() == '\r') raw_line.remove_suffix(1);

            wrap_single_paragraph(raw_line, max_cols, out);

            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        return out;
    }

    [[nodiscard]] static std::vector<std::vector<std::string>> paginate(
        std::string_view text, size_t max_cols, size_t lines_per_page = 42) {
        if (lines_per_page == 0) lines_per_page = 42;
        const auto wrapped = wrap_text(text, max_cols);
        std::vector<std::vector<std::string>> pages;
        std::vector<std::string> current_page;

        for (const auto& line : wrapped) {
            std::string_view tr = line;
            while (!tr.empty() && (tr.front() == ' ' || tr.front() == '\t')) tr.remove_prefix(1);
            while (!tr.empty() && (tr.back() == ' ' || tr.back() == '\t')) tr.remove_suffix(1);

            if (tr == "---") {
                pages.push_back(std::move(current_page));
                current_page.clear();
                continue;
            }

            current_page.push_back(line);
            if (current_page.size() >= lines_per_page) {
                pages.push_back(std::move(current_page));
                current_page.clear();
            }
        }

        if (!current_page.empty() || pages.empty()) {
            pages.push_back(std::move(current_page));
        }
        return pages;
    }

private:
    static void wrap_single_paragraph(std::string_view para, size_t max_cols, std::vector<std::string>& out) {
        if (para.size() <= max_cols) {
            out.emplace_back(para);
            return;
        }

        size_t cursor = 0;
        while (cursor < para.size()) {
            const size_t remaining = para.size() - cursor;
            if (remaining <= max_cols) {
                out.emplace_back(para.substr(cursor));
                break;
            }

            size_t break_pos = para.rfind(' ', cursor + max_cols);
            if (break_pos == std::string_view::npos || break_pos <= cursor) {
                // Hard-break long unbroken token at max_cols
                out.emplace_back(para.substr(cursor, max_cols));
                cursor += max_cols;
            } else {
                out.emplace_back(para.substr(cursor, break_pos - cursor));
                cursor = break_pos + 1;
                while (cursor < para.size() && para[cursor] == ' ') ++cursor;
            }
        }
    }
};

} // namespace bos::word
