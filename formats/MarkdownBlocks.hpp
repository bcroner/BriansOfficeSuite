#pragma once
#include "MarkdownTable.hpp"
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace bos::formats {

// The structure of a BriansWord document, as the Word and PDF writers need it
struct TextRun {
    std::string text;
    bool bold{false};
    bool italic{false};
    bool code{false};
};

struct TextBlock {
    enum class Kind : uint8_t { Paragraph, Heading, Bullet, Ordered, Quote, Code, Table, PageBreak };
    Kind kind{Kind::Paragraph};
    int level{0};  // Heading 1..6, or list nesting from 0
    int number{0}; // Ordered lists
    std::string text;
    bos::word::MarkdownTable table;
};

class MarkdownBlocks {
public:
    [[nodiscard]] static std::vector<TextBlock> parse(std::string_view doc) {
        const auto tables = bos::word::MarkdownTableParser::parse_tables(doc);
        std::vector<std::string_view> lines;
        for (size_t pos = 0; pos <= doc.size();) {
            size_t nl = doc.find('\n', pos);
            if (nl == std::string_view::npos) nl = doc.size();
            std::string_view line = doc.substr(pos, nl - pos);
            if (line.ends_with('\r')) line.remove_suffix(1);
            lines.push_back(line);
            pos = nl + 1;
        }

        std::vector<TextBlock> out;
        size_t next_table = 0;
        bool in_code = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view line = lines[i];
            if (trim(line).starts_with("```")) { in_code = !in_code; continue; }
            if (in_code) { out.push_back({TextBlock::Kind::Code, 0, 0, std::string(line), {}}); continue; }
            while (next_table < tables.size() && tables[next_table].start_line < i) ++next_table;
            if (next_table < tables.size() && tables[next_table].start_line == i) {
                out.push_back({TextBlock::Kind::Table, 0, 0, {}, tables[next_table]});
                i = tables[next_table++].end_line;
                continue;
            }
            const size_t indent = line.find_first_not_of(" \t");
            const std::string_view body = trim(line);
            if (body == "---" || body == "\f") { out.push_back({TextBlock::Kind::PageBreak, 0, 0, {}, {}}); continue; }
            size_t hashes = 0;
            while (hashes < body.size() && body[hashes] == '#') ++hashes;
            if (hashes >= 1 && hashes <= 6 && hashes < body.size() && body[hashes] == ' ') {
                out.push_back({TextBlock::Kind::Heading, static_cast<int>(hashes), 0, std::string(trim(body.substr(hashes))), {}});
                continue;
            }
            const int level = indent == std::string_view::npos ? 0 : static_cast<int>(std::min<size_t>(indent / 2, 5));
            if (body.starts_with("- ") || body.starts_with("* ") || body.starts_with("+ ")) {
                out.push_back({TextBlock::Kind::Bullet, level, 0, std::string(trim(body.substr(2))), {}});
                continue;
            }
            size_t digits = 0;
            while (digits < body.size() && digits < 6 && std::isdigit(static_cast<unsigned char>(body[digits])) != 0) ++digits;
            if (digits > 0 && body.substr(digits).starts_with(". ")) {
                out.push_back({TextBlock::Kind::Ordered, level, std::stoi(std::string(body.substr(0, digits))), std::string(trim(body.substr(digits + 2))), {}});
                continue;
            }
            if (body.starts_with(">")) { out.push_back({TextBlock::Kind::Quote, 0, 0, std::string(trim(body.substr(1))), {}}); continue; }
            out.push_back({TextBlock::Kind::Paragraph, 0, 0, std::string(line), {}});
        }
        while (!out.empty() && out.back().kind == TextBlock::Kind::Paragraph && out.back().text.empty()) out.pop_back();
        return out;
    }

    // Splits **bold**, *italic* and `code`; a marker without its partner stays as text
    [[nodiscard]] static std::vector<TextRun> runs(std::string_view s) {
        std::vector<TextRun> out;
        TextRun cur;
        const auto flush = [&] {
            if (!cur.text.empty()) out.push_back(cur);
            cur.text.clear();
        };
        const auto spaced = [&](size_t i) { return i >= s.size() || std::isspace(static_cast<unsigned char>(s[i])) != 0; };
        for (size_t i = 0; i < s.size();) {
            if (s[i] == '\\' && i + 1 < s.size() && std::ispunct(static_cast<unsigned char>(s[i + 1])) != 0) { cur.text.push_back(s[i + 1]); i += 2; continue; }
            if (s[i] == '`') {
                const size_t end = s.find('`', i + 1);
                if (end != std::string_view::npos && end > i + 1) {
                    flush();
                    TextRun code = cur;
                    code.code = true;
                    code.text = std::string(s.substr(i + 1, end - i - 1));
                    out.push_back(std::move(code));
                    i = end + 1;
                    continue;
                }
            }
            if (s.substr(i).starts_with("**") && (cur.bold || (!spaced(i + 2) && s.find("**", i + 2) != std::string_view::npos))) { flush(); cur.bold = !cur.bold; i += 2; continue; }
            if (s[i] == '*' && !s.substr(i).starts_with("**") && (cur.italic || (!spaced(i + 1) && s.find('*', i + 1) != std::string_view::npos))) { flush(); cur.italic = !cur.italic; ++i; continue; }
            cur.text.push_back(s[i++]);
        }
        flush();
        return out;
    }

private:
    static std::string_view trim(std::string_view s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
        return s;
    }
};

} // namespace bos::formats
