#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

enum class BufferSource : uint8_t {
    Original = 0,
    Add      = 1
};

struct Piece {
    BufferSource source{BufferSource::Original};
    size_t start{0};
    size_t length{0};
};

struct MathBlock {
    size_t offset{0};
    std::string latex;
    bool display_mode{false};
};

class PieceTable {
public:
    PieceTable() = default;

    explicit PieceTable(std::string initial_text)
        : original_buffer_(std::move(initial_text)) {
        if (!original_buffer_.empty()) {
            pieces_.push_back(Piece{BufferSource::Original, 0, original_buffer_.size()});
        }
    }

    [[nodiscard]] size_t length() const noexcept {
        size_t total = 0;
        for (const auto& p : pieces_) total += p.length;
        return total;
    }

    void insert(size_t pos, std::string_view text) {
        if (text.empty()) return;
        const size_t add_offset = add_buffer_.size();
        add_buffer_.append(text);
        const Piece new_piece{BufferSource::Add, add_offset, text.size()};

        if (pieces_.empty() || pos >= length()) {
            pieces_.push_back(new_piece);
            return;
        }

        size_t cursor = 0;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            Piece& p = pieces_[i];
            if (pos == cursor) {
                pieces_.insert(pieces_.begin() + static_cast<ptrdiff_t>(i), new_piece);
                return;
            }
            if (pos > cursor && pos < cursor + p.length) {
                const size_t left_len = pos - cursor;
                const size_t right_len = p.length - left_len;
                Piece left{p.source, p.start, left_len};
                Piece right{p.source, p.start + left_len, right_len};
                pieces_[i] = left;
                pieces_.insert(pieces_.begin() + static_cast<ptrdiff_t>(i + 1), {new_piece, right});
                return;
            }
            cursor += p.length;
        }
    }

    void erase(size_t pos, size_t count) {
        if (count == 0 || pieces_.empty()) return;
        std::string flat = str();
        if (pos >= flat.size()) return;
        flat.erase(pos, std::min(count, flat.size() - pos));
        original_buffer_ = std::move(flat);
        add_buffer_.clear();
        pieces_.clear();
        if (!original_buffer_.empty()) {
            pieces_.push_back(Piece{BufferSource::Original, 0, original_buffer_.size()});
        }
    }

    [[nodiscard]] std::string str() const {
        std::string out;
        out.reserve(length());
        for (const auto& p : pieces_) {
            const std::string& src = (p.source == BufferSource::Original) ? original_buffer_ : add_buffer_;
            out.append(src.data() + p.start, p.length);
        }
        return out;
    }

    // Extracts inline ($...$) and display ($$...$$) LaTeX equations
    [[nodiscard]] std::vector<MathBlock> extract_latex_blocks() const {
        std::vector<MathBlock> blocks;
        const std::string text = str();
        size_t i = 0;
        while (i < text.size()) {
            if (text[i] == '$') {
                const bool display = (i + 1 < text.size() && text[i + 1] == '$');
                const size_t delim_len = display ? 2 : 1;
                const std::string delim = display ? "$$" : "$";
                const size_t end = text.find(delim, i + delim_len);
                if (end != std::string::npos) {
                    blocks.push_back(MathBlock{
                        i,
                        text.substr(i + delim_len, end - (i + delim_len)),
                        display
                    });
                    i = end + delim_len;
                    continue;
                }
            }
            ++i;
        }
        return blocks;
    }

private:
    std::string original_buffer_;
    std::string add_buffer_;
    std::vector<Piece> pieces_;
};

} // namespace bos::word
