#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace bos::sheets {

enum class ValidationRuleKind : uint8_t {
    None         = 0,
    DropdownList = 1,
    NumericRange = 2
};

struct CellValidationRule {
    ValidationRuleKind kind{ValidationRuleKind::None};
    std::vector<std::string> allowed_items;
    double min_value{0.0};
    double max_value{0.0};
    bool case_sensitive{false};
};

class CellValidationStore {
public:
    void set_dropdown_list(size_t sheet_idx, uint32_t col, size_t row, std::vector<std::string> items, bool case_sensitive = false) {
        CellValidationRule rule;
        rule.kind = ValidationRuleKind::DropdownList;
        rule.allowed_items = std::move(items);
        rule.case_sensitive = case_sensitive;
        rules_[make_key(sheet_idx, col, row)] = std::move(rule);
    }

    void set_numeric_range(size_t sheet_idx, uint32_t col, size_t row, double min_val, double max_val) {
        CellValidationRule rule;
        rule.kind = ValidationRuleKind::NumericRange;
        rule.min_value = std::min(min_val, max_val);
        rule.max_value = std::max(min_val, max_val);
        rules_[make_key(sheet_idx, col, row)] = std::move(rule);
    }

    void clear_rule(size_t sheet_idx, uint32_t col, size_t row) {
        rules_.erase(make_key(sheet_idx, col, row));
    }

    [[nodiscard]] const CellValidationRule* find_rule(size_t sheet_idx, uint32_t col, size_t row) const {
        const auto it = rules_.find(make_key(sheet_idx, col, row));
        return (it != rules_.end()) ? &it->second : nullptr;
    }

    [[nodiscard]] bool validate_input(size_t sheet_idx, uint32_t col, size_t row, std::string_view input) const {
        const CellValidationRule* rule = find_rule(sheet_idx, col, row);
        if (rule == nullptr || rule->kind == ValidationRuleKind::None) return true;

        std::string_view tr = trim(input);
        if (tr.empty()) return true; // Allow clearing cell

        if (rule->kind == ValidationRuleKind::DropdownList) {
            for (const auto& item : rule->allowed_items) {
                if (rule->case_sensitive) {
                    if (item == tr) return true;
                } else {
                    if (to_lower(item) == to_lower(tr)) return true;
                }
            }
            return false;
        }

        if (rule->kind == ValidationRuleKind::NumericRange) {
            char* endp = nullptr;
            const std::string s(tr);
            const double val = std::strtod(s.c_str(), &endp);
            if (endp == s.c_str() || *endp != '\0') return false;
            return val >= rule->min_value && val <= rule->max_value;
        }

        return true;
    }

private:
    std::unordered_map<std::string, CellValidationRule> rules_;

    [[nodiscard]] static std::string make_key(size_t sheet_idx, uint32_t col, size_t row) {
        return std::to_string(sheet_idx) + ":" + std::to_string(col) + ":" + std::to_string(row);
    }

    [[nodiscard]] static std::string_view trim(std::string_view sv) noexcept {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    }

    [[nodiscard]] static std::string to_lower(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }
};

} // namespace bos::sheets
