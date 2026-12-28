#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bos::word {

class IpynbExporter {
public:
    [[nodiscard]] static std::string to_ipynb(std::string_view markdown,
                                              std::string_view kernel_name = "python3") {
        struct Cell {
            bool is_code{false};
            std::vector<std::string> lines;
        };

        std::vector<Cell> cells;
        Cell current_md{false, {}};
        Cell current_code{true, {}};
        bool in_code = false;

        const auto lines = split_lines(markdown);
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string_view raw = lines[i];
            std::string_view tr = trim(raw);

            if (tr.starts_with("```")) {
                if (!in_code) {
                    if (!current_md.lines.empty()) {
                        cells.push_back(std::move(current_md));
                        current_md = Cell{false, {}};
                    }
                    in_code = true;
                } else {
                    cells.push_back(std::move(current_code));
                    current_code = Cell{true, {}};
                    in_code = false;
                }
                continue;
            }

            if (in_code) {
                current_code.lines.emplace_back(raw);
            } else {
                if (tr.empty() && current_md.lines.empty()) continue;
                current_md.lines.emplace_back(raw);
            }
        }

        if (in_code && !current_code.lines.empty()) {
            cells.push_back(std::move(current_code));
        } else if (!current_md.lines.empty()) {
            while (!current_md.lines.empty() && trim(current_md.lines.back()).empty()) {
                current_md.lines.pop_back();
            }
            if (!current_md.lines.empty()) {
                cells.push_back(std::move(current_md));
            }
        }

        const std::string kname = trim(kernel_name).empty() ? "python3" : std::string(trim(kernel_name));
        std::string json;
        json.reserve(markdown.size() * 2 + 512);
        json += "{\n";
        json += "  \"nbformat\": 4,\n";
        json += "  \"nbformat_minor\": 5,\n";
        json += "  \"metadata\": {\n";
        json += "    \"kernelspec\": {\n";
        json += "      \"display_name\": \"" + escape_json(kname) + "\",\n";
        json += "      \"language\": \"" + escape_json(kname) + "\",\n";
        json += "      \"name\": \"" + escape_json(kname) + "\"\n";
        json += "    }\n";
        json += "  },\n";
        json += "  \"cells\": [\n";

        for (size_t c = 0; c < cells.size(); ++c) {
            const auto& cell = cells[c];
            json += "    {\n";
            json += "      \"cell_type\": \"" + std::string(cell.is_code ? "code" : "markdown") + "\",\n";
            json += "      \"id\": \"bos-cell-" + std::to_string(c + 1) + "\",\n";
            json += "      \"metadata\": {},\n";
            if (cell.is_code) {
                json += "      \"execution_count\": null,\n";
                json += "      \"outputs\": [],\n";
            }
            json += "      \"source\": [\n";
            for (size_t l = 0; l < cell.lines.size(); ++l) {
                std::string line_with_nl = cell.lines[l];
                if (l + 1 < cell.lines.size()) line_with_nl.push_back('\n');
                json += "        \"" + escape_json(line_with_nl) + "\"";
                if (l + 1 < cell.lines.size()) json += ",";
                json += "\n";
            }
            json += "      ]\n";
            json += "    }";
            if (c + 1 < cells.size()) json += ",";
            json += "\n";
        }

        json += "  ]\n";
        json += "}\n";
        return json;
    }

    static bool export_file(const std::filesystem::path& output_path,
                            std::string_view markdown,
                            std::string_view kernel_name = "python3") {
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string json = to_ipynb(markdown, kernel_name);
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        return out.good();
    }

private:
    [[nodiscard]] static std::string escape_json(std::string_view sv) {
        std::string out;
        out.reserve(sv.size() + 16);
        for (unsigned char ch : sv) {
            switch (ch) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:   out.push_back(static_cast<char>(ch)); break;
            }
        }
        return out;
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
