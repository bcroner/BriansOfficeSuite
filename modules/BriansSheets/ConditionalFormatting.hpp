#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace bos::sheets {

struct ConditionalFormatRule {
    std::string op{"="};
    std::string threshold_raw;
    uint32_t bg_argb{0xFF10B981U};
};

class ConditionalFormatStore {
public:
    void add_rule(size_t sheet_idx, uint32_t col, size_t row, std::string op, std::string threshold, uint32_t bg_argb) {
        rules_[make_key(sheet_idx, col, row)].push_back(ConditionalFormatRule{
            std::move(op), std::move(threshold), bg_argb
        });
    }

    void clear_rules(size_t sheet_idx, uint32_t col, size_t row) {
        rules_.erase(make_key(sheet_idx, col, row));
    }

    [[nodiscard]] std::optional<uint32_t> evaluate_cell_bg(size_t sheet_idx, uint32_t col, size_t row, const CellValue& cell) const {
        const auto it = rules_.find(make_key(sheet_idx, col, row));
        if (it == rules_.end()) return std::nullopt;
        for (const auto& rule : it->second) {
            if (matches_rule(cell, rule)) return rule.bg_argb;
        }
        return std::nullopt;
    }

private:
    std::unordered_map<std::string, std::vector<ConditionalFormatRule>> rules_;

    [[nodiscard]] static bool matches_rule(const CellValue& cell, const ConditionalFormatRule& rule) {
        if (std::holds_alternative<std::monostate>(cell)) return false;

        char* endp = nullptr;
        const double rhs_num = std::strtod(rule.threshold_raw.c_str(), &endp);
        const bool rhs_is_num = (endp != rule.threshold_raw.c_str() && *endp == '\0');

        if (std::holds_alternative<double>(cell) && rhs_is_num) {
            const double lhs = std::get<double>(cell);
            if (rule.op == "<")  return lhs < rhs_num;
            if (rule.op == "<=") return lhs <= rhs_num;
            if (rule.op == ">")  return lhs > rhs_num;
            if (rule.op == ">=") return lhs >= rhs_num;
            if (rule.op == "=" || rule.op == "==") return std::abs(lhs - rhs_num) < 1e-9;
            if (rule.op == "!=" || rule.op == "<>") return std::abs(lhs - rhs_num) >= 1e-9;
        }

        if (std::holds_alternative<std::string>(cell)) {
            const std::string lhs = to_lower(std::get<std::string>(cell));
            const std::string rhs = to_lower(rule.threshold_raw);
            if (rule.op == "=" || rule.op == "==") return lhs == rhs;
            if (rule.op == "!=" || rule.op == "<>") return lhs != rhs;
        }
        return false;
    }

    [[nodiscard]] static std::string make_key(size_t sheet_idx, uint32_t col, size_t row) {
        return std::to_string(sheet_idx) + ":" + std::to_string(col) + ":" + std::to_string(row);
    }

    [[nodiscard]] static std::string to_lower(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }
};

} // namespace bos::sheets
