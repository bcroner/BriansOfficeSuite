#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bos::word {

class LatexExporter {
public:
    [[nodiscard]] static std::string to_latex(std::string_view markdown,
                                              std::string_view doc_title = "BriansWord Document") {
        std::string tex;
        tex.reserve(markdown.size() * 2 + 512);

        tex += "\\documentclass[11pt]{article}\n";
        tex += "\\usepackage[utf8]{inputenc}\n";
        tex += "\(\usepackage{amsmath,amssymb}\\)n";
        tex += "\(\usepackage{listings}\\)n";
        tex += "\(\title{" + escape_latex(doc_title) + "}\\)n";
        tex += "\\date{}\n";
        tex += "\(\begin{document}\\)n";
        tex += "\\maketitle\n\n";

        const auto lines = split_lines(markdown);
        bool in_code = false;
        bool in_enum = false;

        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (in_enum) {
                    tex += "\\end{enumerate}\n";
                    in_enum = false;
                }
                if (!in_code) {
                    tex += "\\begin{lstlisting}\n";
                    in_code = true;
                } else {
                    tex += "\\end{lstlisting}\n\n";
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                tex.append(raw);
                tex.push_back('\n');
                continue;
            }

            if (tr.empty()) {
                if (in_enum) {
                    tex += "\\end{enumerate}\n";
                    in_enum = false;
                }
                tex.push_back('\n');
                continue;
            }

            if (const auto item = parse_ordered_item(tr); item.has_value()) {
                if (!in_enum) {
                    tex += "\\begin{enumerate}\n";
                    in_enum = true;
                }
                tex += "  \\item " + format_inline(*item) + "\n";
                continue;
            }

            if (in_enum) {
                tex += "\\end{enumerate}\n\n";
                in_enum = false;
            }

            if (tr.starts_with("### ")) {
                tex += "\\subsubsection{" + format_inline(trim(tr.substr(4))) + "}\n";
            } else if (tr.starts_with("## ")) {
                tex += "\\subsection{" + format_inline(trim(tr.substr(3))) + "}\n";
            } else if (tr.starts_with("# ")) {
                tex += "\\section{" + format_inline(trim(tr.substr(2))) + "}\n";
            } else if (tr.starts_with("> ")) {
                tex += "\\begin{quote}\n" + format_inline(trim(tr.substr(2))) + "\n\\end{quote}\n";
            } else if (tr == "---") {
                tex += "\\newpage\n";
            } else {
                tex += format_inline(tr) + "\n\n";
            }
        }

        if (in_code) tex += "\\end{lstlisting}\n";
        if (in_enum) tex += "\\end{enumerate}\n";
        tex += "\\end{document}\n";
        return tex;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view doc_title = "BriansWord Document") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string tex = to_latex(markdown, doc_title);
        out.write(tex.data(), static_cast<std::streamsize>(tex.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string format_inline(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 32);
        bool bold = false;
        bool code = false;
        bool math = false;

        for (size_t i = 0; i < sv.size(); ++i) {
            if (!code && !math && i + 1 < sv.size() && sv[i] == '*' && sv[i + 1] == '*') {
                out += bold ? "}" : "\\textbf{";
                bold = !bold;
                ++i;
                continue;
            }
            if (!math && sv[i] == '`') {
                out += code ? "}" : "\\texttt{";
                code = !code;
                continue;
            }
            if (!code && sv[i] == '$') {
                out.push_back('$');
                math = !math;
                continue;
            }
            if (math) {
                out.push_back(sv[i]);
            } else {
                append_escaped_char(out, sv[i]);
            }
        }
        if (math) out.push_back('$');
        if (code) out.push_back('}');
        if (bold) out.push_back('}');
        return out;
    }

    [[nodiscard]] static std::string escape_latex(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 16);
        for (char ch : sv) append_escaped_char(out, ch);
        return out;
    }

    static void append_escaped_char(std::string& out, char ch) {
        switch (ch) {
            case '\\': out += "\\textbackslash{}"; break;
            case '&':  out += "\\&"; break;
            case '%':  out += "\\%"; break;
            case '$':  out += "\\$"; break;
            case '#':  out += "\\#"; break;
            case '_':  out += "\\_"; break;
            case '{':  out += "\\{"; break;
            case '}':  out += "\\}"; break;
            case '~':  out += "\\textasciitilde{}"; break;
            case '^':  out += "\\textasciicircum{}"; break;
            default:   out.push_back(ch); break;
        }
    }

    [[nodiscard]] static std::optional<std::string_view> parse_ordered_item(std::string_view line) noexcept {
        size_t i = 0;
        while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) ++i;
        if (i == 0 || i + 1 >= line.size() || line[i] != '.' || line[i + 1] != ' ') return std::nullopt;
        return trim(line.substr(i + 2));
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
