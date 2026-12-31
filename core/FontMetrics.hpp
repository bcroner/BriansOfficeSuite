#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::core {

// Advance widths of the standard PDF fonts Helvetica and Helvetica-Bold, in 1/1000 em
class FontMetrics {
public:
    using Measure = std::function<float(std::string_view text, float size, bool bold)>;

    [[nodiscard]] static float text_width(std::string_view utf8, float size, bool bold) {
        uint32_t total = 0;
        for (char c : utf8) {
            const auto b = static_cast<unsigned char>(c);
            if ((b & 0xC0U) == 0x80U) continue; // Counted with the first byte of the character
            total += b >= 32 && b < 127 ? (bold ? kBold : kRegular)[b - 32] : (b < 32 ? 0U : 556U);
        }
        return static_cast<float>(total) * size / 1000.0f;
    }

    // Breaks text into lines no wider than `width`; long words are split
    [[nodiscard]] static std::vector<std::string> wrap(std::string_view text, float size, bool bold, float width, const Measure& measure) {
        std::vector<std::string> out;
        size_t pos = 0;
        while (pos <= text.size()) {
            const size_t nl = std::min(text.find('\n', pos), text.size());
            std::string_view para = text.substr(pos, nl - pos);
            pos = nl + 1;
            std::string line;
            while (!para.empty()) {
                const size_t word_end = std::min(para.find(' '), para.size());
                std::string word(para.substr(0, word_end));
                para.remove_prefix(std::min(para.size(), word_end + 1));
                const std::string joined = line.empty() ? word : line + " " + word;
                if (measure(joined, size, bold) <= width) { line = joined; continue; }
                if (!line.empty()) out.push_back(std::move(line));
                while (measure(word, size, bold) > width && word.size() > 1) {
                    size_t n = word.size() - 1;
                    while (n > 1 && ((static_cast<unsigned char>(word[n]) & 0xC0U) == 0x80U || measure(std::string_view(word).substr(0, n), size, bold) > width)) --n;
                    if ((static_cast<unsigned char>(word[n]) & 0xC0U) == 0x80U) break;
                    out.push_back(word.substr(0, n));
                    word.erase(0, n);
                }
                line = word;
            }
            out.push_back(std::move(line));
        }
        return out;
    }

private:
    static constexpr std::array<uint16_t, 95> kRegular{
        278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
        1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
        333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584};
    static constexpr std::array<uint16_t, 95> kBold{
        278, 333, 474, 556, 556, 889, 722, 238, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 333, 333, 584, 584, 584, 611,
        975, 722, 722, 722, 722, 667, 611, 778, 722, 278, 556, 722, 611, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 333, 278, 333, 584, 556,
        333, 556, 611, 556, 611, 556, 333, 611, 611, 278, 278, 556, 278, 889, 611, 611, 611, 611, 389, 556, 333, 611, 556, 778, 556, 556, 500, 389, 280, 389, 584};
};

} // namespace bos::core
