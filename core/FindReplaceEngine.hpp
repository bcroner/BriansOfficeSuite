#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::core {

struct TextMatch {
    size_t offset{0};
    size_t length{0};
};

struct SheetCellMatch {
    size_t sheet_index{0};
    uint32_t col{0};
    size_t row{0};
};

class FindReplaceEngine {
public:
    // Finds all non-overlapping occurrences of needle in haystack starting at start_offset
    [[nodiscard]] static std::vector<TextMatch> find_all_text(
        std::string_view haystack,
        std::string_view needle) {
        std::vector<TextMatch> out;
        if (needle.empty() || needle.size() > haystack.size()) return out;

        size_t pos = 0;
        while ((pos = haystack.find(needle, pos)) != std::string_view::npos) {
            out.push_back({pos, needle.size()});
            pos += needle.size();
        }
        return out;
    }

    // Finds the next occurrence wrapping around the end of haystack
    [[nodiscard]] static std::optional<TextMatch> find_next_text(
        std::string_view haystack,
        std::string_view needle,
        size_t start_offset = 0) {
        if (needle.empty() || haystack.empty()) return std::nullopt;
        const size_t clamped = (start_offset <= haystack.size()) ? start_offset : 0;

        size_t pos = haystack.find(needle, clamped);
        if (pos == std::string_view::npos && clamped > 0) {
            pos = haystack.find(needle, 0);
        }
        if (pos == std::string_view::npos) return std::nullopt;
        return TextMatch{pos, needle.size()};
    }

    // Replaces all occurrences in a string and returns the replacement count
    static size_t replace_all_in_string(
        std::string& target,
        std::string_view needle,
        std::string_view replacement) {
        if (needle.empty()) return 0;
        size_t count = 0;
        size_t pos = 0;
        while ((pos = target.find(needle, pos)) != std::string::npos) {
            target.replace(pos, needle.size(), replacement);
            pos += replacement.size();
            ++count;
        }
        return count;
    }
};

} // namespace bos::core
