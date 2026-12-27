#pragma once
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class RtfExporter {
public:
    [[nodiscard]] static std::string to_rtf(std::string_view markdown) {
        std::string rtf;
        rtf.reserve(markdown.size() * 2 + 512);

        rtf += "{\\rtf1\\ansi\\deff0\n";
        rtf += "{\\fonttbl{\\f0\\fnil\\fcharset0 Helvetica;}{\\f1\\fmodern\\fcharset0 Courier New;}}\n";
        rtf += "{\\colortbl;\\red15\\green23\\blue42;\\red30\\green27\\blue75;}\n";
        rtf += "\\viewkind4\\uc1\\pard\\cf1\\f0\\fs22\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                in_code = !in_code;
                continue;
            }

            if (in_code) {
                rtf += "{\\f1\\fs20 " + escape_rtf(raw) + "}\\par\n";
                continue;
            }

            if (tr.empty()) {
                rtf += "\\par\n";
                continue;
            }

            size_t num_end = 0;
            while (num_end < tr.size() && std::isdigit(static_cast<unsigned char>(tr[num_end]))) ++num_end;
            if (num_end > 0 && num_end + 1 < tr.size() && tr[num_end] == '.' && tr[num_end + 1] == ' ') {
                const std::string num_lbl(tr.substr(0, num_end + 1));
                rtf += "{\\pard\\li360\\fi-180 " + num_lbl + "\\tab " + format_inline(trim(tr.substr(num_end + 2))) + "\\par}\n";
            } else if (tr.starts_with("> ")) {
                rtf += "{\\pard\\li480\\cf2{\\i " + format_inline(trim(tr.substr(2))) + "}\\par}\n";
            } else if (tr.starts_with("### ")) {
                rtf += "{\\cf2\\b\\fs26 " + format_inline(trim(tr.substr(4))) + "}\\par\n";
            } else if (tr.starts_with("## ")) {
                rtf += "{\\cf2\\b\\fs30 " + format_inline(trim(tr.substr(3))) + "}\\par\n";
            } else if (tr.starts_with("# ")) {
                rtf += "{\\cf2\\b\\fs36 " + format_inline(trim(tr.substr(2))) + "}\\par\n";
            } else {
                rtf += format_inline(tr) + "\\par\n";
            }
        }

        rtf += "}\n";
        return rtf;
    }

    static bool export_file(const std::filesystem::path& output_path, std::string_view markdown) {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string rtf = to_rtf(markdown);
        out.write(rtf.data(), static_cast<std::streamsize>(rtf.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string format_inline(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 32);
        bool bold = false;
        bool code = false;

        for (size_t i = 0; i < sv.size(); ++i) {
            if (!code && i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                out += bold ? "}" : "{\\b ";
                bold = !bold;
                ++i;
                continue;
            }
            if (sv[i] == '`') {
                out += code ? "}" : "{\\f1 ";
                code = !code;
                continue;
            }
            append_escaped_char(out, static_cast<unsigned char>(sv[i]));
        }
        if (code) out += "}";
        if (bold) out += "}";
        return out;
    }

    [[nodiscard]] static std::string escape_rtf(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 16);
        for (unsigned char ch : sv) {
            append_escaped_char(out, ch);
        }
        return out;
    }

    static void append_escaped_char(std::string& out, unsigned char ch) {
        if (ch == '\\') out += "\\\\";
        else if (ch == '{') out += "\\{";
        else if (ch == '}') out += "\\}";
        else if (ch >= 0x80) {
            out += "\\u" + std::to_string(static_cast<int>(ch)) + "?";
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }

    [[nodiscard]] static std::vector<std::string_view> split_lines(std::string_view text) {
        std::vector<std::string_view> out;
        size_t pos = 0;
        while (pos <= text.size()) {
            const size_t nl = text.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            out.push_back(line);
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        return out;
    }

    [[nodiscard]] static std::string_view trim(std::string_view sv) noexcept {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    }
};

} // namespace bos::word
