#pragma once
#include "ColumnStore.hpp"
#include "FormulaEvaluator.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace bos::sheets {

struct CrossCellCoord {
    std::string sheet_name;
    uint32_t col{0};
    size_t row{0};
};

class CrossSheetEvaluator {
public:
    [[nodiscard]] static std::optional<CrossCellCoord> parse_cross_ref(std::string_view token) {
        while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) token.remove_prefix(1);
        while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) token.remove_suffix(1);
        if (token.empty()) return std::nullopt;

        CrossCellCoord out;
        const size_t bang = token.find('!');
        std::string_view cell_part = token;
        if (bang != std::string_view::npos) {
            std::string_view s_part = token.substr(0, bang);
            if (s_part.size() >= 2 && s_part.front() == '\'' && s_part.back() == '\'') {
                s_part = s_part.substr(1, s_part.size() - 2);
            }
            out.sheet_name = std::string(s_part);
            cell_part = token.substr(bang + 1);
        }

        size_t i = 0;
        uint32_t col = 0;
        while (i < cell_part.size() && std::isalpha(static_cast<unsigned char>(cell_part[i]))) {
            const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(cell_part[i])));
            col = col * 26 + static_cast<uint32_t>(up - 'A' + 1);
            ++i;
        }
        if (i == 0 || i >= cell_part.size()) return std::nullopt;

        size_t row_1based = 0;
        while (i < cell_part.size() && std::isdigit(static_cast<unsigned char>(cell_part[i]))) {
            row_1based = row_1based * 10 + static_cast<size_t>(cell_part[i] - '0');
            ++i;
        }
        if (i != cell_part.size() || row_1based == 0) return std::nullopt;

        out.col = col - 1;
        out.row = row_1based - 1;
        return out;
    }

    [[nodiscard]] static std::vector<CrossCellCoord> extract_references(
        std::string_view formula,
        std::string_view default_sheet) {
        std::vector<CrossCellCoord> refs;
        if (!formula.empty() && formula.front() == '=') formula.remove_prefix(1);

        size_t i = 0;
        while (i < formula.size()) {
            if (formula[i] == '\'') {
                const size_t end_q = formula.find('\'', i + 1);
                if (end_q != std::string_view::npos && end_q + 1 < formula.size() && formula[end_q + 1] == '!') {
                    size_t c_end = end_q + 2;
                    while (c_end < formula.size() && std::isalnum(static_cast<unsigned char>(formula[c_end]))) ++c_end;
                    if (auto coord = parse_cross_ref(formula.substr(i, c_end - i))) {
                        refs.push_back(std::move(*coord));
                    }
                    i = c_end;
                    continue;
                }
            }
            if (std::isalpha(static_cast<unsigned char>(formula[i]))) {
                size_t end = i;
                while (end < formula.size() &&
                       (std::isalnum(static_cast<unsigned char>(formula[end])) || formula[end] == '!')) {
                    ++end;
                }
                const std::string_view tok = formula.substr(i, end - i);
                if (end < formula.size() && formula[end] == '(') {
                    i = end;
                    continue;
                }
                if (auto coord = parse_cross_ref(tok)) {
                    if (coord->sheet_name.empty()) coord->sheet_name = std::string(default_sheet);
                    refs.push_back(std::move(*coord));
                }
                i = end;
                continue;
            }
            ++i;
        }
        return refs;
    }

    static bool evaluate_in_workbook(WorkbookStore& wb,
                                     size_t active_sheet_idx,
                                     uint32_t target_col,
                                     size_t target_row,
                                     std::string_view formula) {
        if (!formula.empty() && formula.front() == '=') formula.remove_prefix(1);
        std::string expanded = expand_cross_ranges(wb, formula);
        expanded = substitute_cross_refs(wb, active_sheet_idx, expanded);
        return FormulaEvaluator::evaluate_into_cell(
            wb.sheets()[active_sheet_idx].store, target_col, target_row, "=" + expanded);
    }

private:
    [[nodiscard]] static const ColumnStore* find_sheet_store(const WorkbookStore& wb, std::string_view name) noexcept {
        for (const auto& tab : wb.sheets()) {
            if (tab.name == name) return &tab.store;
        }
        return nullptr;
    }

    [[nodiscard]] static double read_numeric(const ColumnStore& store, uint32_t col, size_t row) noexcept {
        auto val = store.get_cell(col, row);
        if (std::holds_alternative<double>(val)) return std::get<double>(val);
        return 0.0;
    }

    [[nodiscard]] static std::string expand_cross_ranges(const WorkbookStore& wb, std::string_view expr) {
        std::string s(expr);
        size_t pos = 0;
        while ((pos = s.find(':', pos)) != std::string::npos) {
            size_t left = pos;
            while (left > 0 && (std::isalnum(static_cast<unsigned char>(s[left - 1])) ||
                                s[left - 1] == '!' || s[left - 1] == '\'' || s[left - 1] == ' ')) {
                if (s[left - 1] == ' ' && (left < 2 || s[left - 2] != '\'')) break;
                --left;
            }
            size_t right = pos + 1;
            while (right < s.size() && std::isalnum(static_cast<unsigned char>(s[right]))) ++right;

            const std::string_view lhs_tok = std::string_view(s).substr(left, pos - left);
            const std::string_view rhs_tok = std::string_view(s).substr(pos + 1, right - (pos + 1));

            auto c1 = parse_cross_ref(lhs_tok);
            auto c2 = parse_cross_ref(rhs_tok);
            if (c1 && c2 && !c1->sheet_name.empty()) {
                const ColumnStore* target_store = find_sheet_store(wb, c1->sheet_name);
                std::string list_str;
                if (target_store) {
                    const uint32_t c_min = std::min(c1->col, c2->col);
                    const uint32_t c_max = std::max(c1->col, c2->col);
                    const size_t r_min = std::min(c1->row, c2->row);
                    const size_t r_max = std::max(c1->row, c2->row);
                    for (uint32_t c = c_min; c <= c_max; ++c) {
                        for (size_t r = r_min; r <= r_max; ++r) {
                            if (!list_str.empty()) list_str += ", ";
                            list_str += std::to_string(read_numeric(*target_store, c, r));
                        }
                    }
                } else {
                    list_str = "0";
                }
                s.replace(left, right - left, list_str);
                pos = left + list_str.size();
                continue;
            }
            pos = right;
        }
        return s;
    }

    [[nodiscard]] static std::string substitute_cross_refs(const WorkbookStore& wb,
                                                           size_t active_sheet_idx,
                                                           std::string_view expr) {
        std::string out;
        out.reserve(expr.size() + 32);
        size_t i = 0;
        while (i < expr.size()) {
            if (expr[i] == '\'') {
                const size_t end_q = expr.find('\'', i + 1);
                if (end_q != std::string_view::npos && end_q + 1 < expr.size() && expr[end_q + 1] == '!') {
                    size_t c_end = end_q + 2;
                    while (c_end < expr.size() && std::isalnum(static_cast<unsigned char>(expr[c_end]))) ++c_end;
                    if (auto coord = parse_cross_ref(expr.substr(i, c_end - i))) {
                        const ColumnStore* st = find_sheet_store(wb, coord->sheet_name);
                        const double v = st ? read_numeric(*st, coord->col, coord->row) : 0.0;
                        out += std::to_string(v);
                        i = c_end;
                        continue;
                    }
                }
            }
            if (std::isalpha(static_cast<unsigned char>(expr[i]))) {
                size_t end = i;
                while (end < expr.size() &&
                       (std::isalnum(static_cast<unsigned char>(expr[end])) || expr[end] == '!')) {
                    ++end;
                }
                const std::string_view tok = expr.substr(i, end - i);
                if (tok.find('!') != std::string_view::npos) {
                    if (auto coord = parse_cross_ref(tok)) {
                        const ColumnStore* st = coord->sheet_name.empty()
                            ? &wb.sheets()[active_sheet_idx].store
                            : find_sheet_store(wb, coord->sheet_name);
                        const double v = st ? read_numeric(*st, coord->col, coord->row) : 0.0;
                        out += std::to_string(v);
                        i = end;
                        continue;
                    }
                }
                out.append(tok);
                i = end;
                continue;
            }
            out.push_back(expr[i]);
            ++i;
        }
        return out;
    }
};

} // namespace bos::sheets
