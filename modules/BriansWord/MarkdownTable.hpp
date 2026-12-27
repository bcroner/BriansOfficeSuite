#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

struct MarkdownTable {
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
    size_t start_line{0};
    size_t end_line{0}; // inclusive line index
};

class MarkdownTableParser {
public:
    // Generates a clean Markdown pipe-table template (e.g., 3 columns x 2 data rows)
    [[nodiscard]] static std::string build_template(size_t data_rows = 2, size_t cols = 3) {
        cols = std::max<size_t>(1, cols);
        data_rows = std::max<size_t>(1, data_rows);

        std::string out = "\n|";
        for (size_t c = 0; c < cols; ++c) {
            out += " Col " + std::to_string(c + 1) + " |";
        }
        out += "\n|";
        for (size_t c = 0; c < cols; ++c) {
            out += " --- |";
        }
        for (size_t r = 0; r < data_rows; ++r) {
            out += "\n|";
            for (size_t c = 0; c < cols; ++c) {
                out += " R" + std::to_string(r + 1) + "C" + std::to_string(c + 1) + " |";
            }
        }
        out += "\n";
        return out;
    }

    // Extracts all Markdown pipe tables from document text
    [[nodiscard]] static std::vector<MarkdownTable> parse_tables(std::string_view doc_text) {
        std::vector<std::string_view> lines;
        size_t pos = 0;
        while (pos <= doc_text.size()) {
            const size_t nl = doc_text.find('\n', pos);
            if (nl == std::string_view::npos) {
                lines.push_back(doc_text.substr(pos));
                break;
            }
            lines.push_back(doc_text.substr(pos, nl - pos));
            pos = nl + 1;
        }

        std::vector<MarkdownTable> tables;
        size_t i = 0;
        while (i + 1 < lines.size()) {
            if (is_pipe_row(lines[i]) && is_separator_row(lines[i + 1])) {
                MarkdownTable tbl;
                tbl.start_line = i;
                tbl.headers = split_cells(lines[i]);
                size_t r_idx = i + 2;
                while (r_idx < lines.size() && is_pipe_row(lines[r_idx])) {
                    tbl.rows.push_back(split_cells(lines[r_idx]));
                    ++r_idx;
                }
                tbl.end_line = r_idx - 1;
                tables.push_back(std::move(tbl));
                i = r_idx;
                continue;
            }
            ++i;
        }
        return tables;
    }

    [[nodiscard]] static bool is_pipe_row(std::string_view line) noexcept {
        line = trim(line);
        return line.size() >= 3 && line.front() == '|' && line.back() == '|';
    }

    [[nodiscard]] static bool is_separator_row(std::string_view line) noexcept {
        if (!is_pipe_row(line)) return false;
        const auto cells = split_cells(line);
        if (cells.empty()) return false;
        for (const auto& cell : cells) {
            if (cell.empty()) return false;
            size_t dashes = 0;
            for (char ch : cell) {
                if (ch == '-') ++dashes;
                else if (ch != ':' && ch != ' ') return false;
            }
            if (dashes < 2) return false;
        }
        return true;
    }

private:
    [[nodiscard]] static std::string_view trim(std::string_view sv) noexcept {
        while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) sv.remove_prefix(1);
        while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) sv.remove_suffix(1);
        return sv;
    }

    [[nodiscard]] static std::vector<std::string> split_cells(std::string_view line) {
        line = trim(line);
        if (!line.empty() && line.front() == '|') line.remove_prefix(1);
        if (!line.empty() && line.back() == '|') line.remove_suffix(1);

        std::vector<std::string> cells;
        size_t pos = 0;
        while (pos <= line.size()) {
            const size_t bar = line.find('|', pos);
            std::string_view raw = (bar == std::string_view::npos)
                ? line.substr(pos)
                : line.substr(pos, bar - pos);
            cells.emplace_back(trim(raw));
            if (bar == std::string_view::npos) break;
            pos = bar + 1;
        }
        return cells;
    }
};

} // namespace bos::word
