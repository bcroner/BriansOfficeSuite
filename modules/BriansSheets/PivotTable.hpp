#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace bos::sheets {

enum class PivotAggOp : uint8_t {
    Sum   = 0,
    Avg   = 1,
    Count = 2
};

struct PivotSpec {
    uint32_t src_min_col{0};
    size_t src_min_row{0};
    uint32_t src_max_col{1};
    size_t src_max_row{5};
    uint32_t group_col{0};
    uint32_t value_col{1};
    PivotAggOp op{PivotAggOp::Sum};
    bool has_header_row{true};
    uint32_t dest_col{3};
    size_t dest_row{0};
};

class PivotTableEngine {
public:
    static size_t materialize(ColumnStore& store, const PivotSpec& spec) {
        struct Accum {
            double sum{0.0};
            size_t count{0};
        };
        std::map<std::string, Accum> groups;

        const size_t start_r = spec.has_header_row ? (spec.src_min_row + 1) : spec.src_min_row;
        for (size_t r = start_r; r <= spec.src_max_row; ++r) {
            const std::string key = cell_as_key(store.get_cell(spec.group_col, r));
            if (key.empty()) continue;

            const auto val_cell = store.get_cell(spec.value_col, r);
            if (spec.op == PivotAggOp::Count) {
                if (!std::holds_alternative<std::monostate>(val_cell)) {
                    groups[key].count += 1;
                }
            } else if (std::holds_alternative<double>(val_cell)) {
                groups[key].sum += std::get<double>(val_cell);
                groups[key].count += 1;
            }
        }

        // Write Pivot Header Row
        const char* op_label = (spec.op == PivotAggOp::Sum) ? "SUM"
                             : (spec.op == PivotAggOp::Avg) ? "AVG" : "COUNT";
        store.set_string(spec.dest_col, spec.dest_row, "Group");
        store.set_string(spec.dest_col + 1, spec.dest_row, op_label);

        size_t out_r = spec.dest_row + 1;
        for (const auto& [k, acc] : groups) {
            store.set_string(spec.dest_col, out_r, k);
            double res = 0.0;
            if (spec.op == PivotAggOp::Sum) res = acc.sum;
            else if (spec.op == PivotAggOp::Avg) res = (acc.count > 0) ? (acc.sum / static_cast<double>(acc.count)) : 0.0;
            else res = static_cast<double>(acc.count);
            store.set_numeric(spec.dest_col + 1, out_r, res);
            ++out_r;
        }
        return groups.size();
    }

private:
    [[nodiscard]] static std::string cell_as_key(const CellValue& cell) {
        if (std::holds_alternative<std::string>(cell)) return std::get<std::string>(cell);
        if (std::holds_alternative<double>(cell)) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", std::get<double>(cell));
            return std::string(buf);
        }
        return {};
    }
};

} // namespace bos::sheets
