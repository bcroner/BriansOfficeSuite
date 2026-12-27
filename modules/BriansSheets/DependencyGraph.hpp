#pragma once
#include "ColumnStore.hpp"
#include "FormulaEvaluator.hpp"
#include "BriansDBDriver.hpp"
#include <algorithm>
#include <cstdint>
#include <queue>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bos::sheets {

struct CellKey {
    uint32_t col{0};
    size_t row{0};

    bool operator==(const CellKey& other) const noexcept {
        return col == other.col && row == other.row;
    }
};

struct CellKeyHash {
    size_t operator()(const CellKey& k) const noexcept {
        const uint64_t packed = (static_cast<uint64_t>(k.col) << 32) ^ static_cast<uint64_t>(k.row);
        return std::hash<uint64_t>{}(packed);
    }
};

class DependencyGraph {
public:
    // Registers a formula cell, extracts all referenced input ranges/cells, and evaluates immediately
    bool set_formula(ColumnStore& store,
                     uint32_t col,
                     size_t row,
                     std::string formula,
                     const BriansDBDriver* sql_driver = nullptr) {
        const CellKey target{col, row};
        clear_dependencies_of(target);

        formulas_[target] = formula;
        auto refs = extract_referenced_cells(formula);

        for (const auto& dep : refs) {
            dependents_[dep].insert(target);
            precedents_[target].insert(dep);
        }

        if (has_cycle(target)) {
            store.set_string(col, row, "#CYCLE!");
            return false;
        }

        return FormulaEvaluator::evaluate_into_cell(store, col, row, formula, sql_driver);
    }

    // Removes a formula from a cell (e.g., when overwritten by a literal value)
    void remove_formula(uint32_t col, size_t row) {
        const CellKey target{col, row};
        clear_dependencies_of(target);
        formulas_.erase(target);
    }

    // Updates a cell's numeric value and topologically recalculates all downstream formula cells
    size_t update_number_and_recalculate(ColumnStore& store,
                                         uint32_t col,
                                         size_t row,
                                         double new_val,
                                         const BriansDBDriver* sql_driver = nullptr) {
        remove_formula(col, row);
        store.set_number(col, row, new_val);
        return propagate_from({col, row}, store, sql_driver);
    }

    // Topologically sorts and recalculates all formula cells affected by a change at `origin`
    size_t propagate_from(const CellKey& origin,
                          ColumnStore& store,
                          const BriansDBDriver* sql_driver = nullptr) {
        // 1. Collect all reachable downstream formula nodes
        std::unordered_set<CellKey, CellKeyHash> dirty;
        std::queue<CellKey> bfs;
        bfs.push(origin);

        while (!bfs.empty()) {
            CellKey curr = bfs.front();
            bfs.pop();
            auto it = dependents_.find(curr);
            if (it == dependents_.end()) continue;
            for (const auto& next : it->second) {
                if (dirty.insert(next).second) {
                    bfs.push(next);
                }
            }
        }

        if (dirty.empty()) return 0;

        // 2. Kahn's topological sort restricted to the dirty subgraph
        std::unordered_map<CellKey, size_t, CellKeyHash> in_degree;
        for (const auto& node : dirty) {
            size_t deg = 0;
            auto pit = precedents_.find(node);
            if (pit != precedents_.end()) {
                for (const auto& pre : pit->second) {
                    if (dirty.contains(pre)) ++deg;
                }
            }
            in_degree[node] = deg;
        }

        std::queue<CellKey> ready;
        for (const auto& [node, deg] : in_degree) {
            if (deg == 0) ready.push(node);
        }

        size_t recalculated = 0;
        while (!ready.empty()) {
            CellKey curr = ready.front();
            ready.pop();

            auto fit = formulas_.find(curr);
            if (fit != formulas_.end()) {
                FormulaEvaluator::evaluate_into_cell(store, curr.col, curr.row, fit->second, sql_driver);
                ++recalculated;
            }

            auto dit = dependents_.find(curr);
            if (dit != dependents_.end()) {
                for (const auto& nxt : dit->second) {
                    auto deg_it = in_degree.find(nxt);
                    if (deg_it != in_degree.end() && deg_it->second > 0) {
                        if (--(deg_it->second) == 0) {
                            ready.push(nxt);
                        }
                    }
                }
            }
        }

        return recalculated;
    }

private:
    void clear_dependencies_of(const CellKey& target) {
        auto pit = precedents_.find(target);
        if (pit != precedents_.end()) {
            for (const auto& pre : pit->second) {
                auto dit = dependents_.find(pre);
                if (dit != dependents_.end()) {
                    dit->second.erase(target);
                }
            }
            precedents_.erase(pit);
        }
    }

    [[nodiscard]] bool has_cycle(const CellKey& start) const {
        std::unordered_set<CellKey, CellKeyHash> visited;
        std::queue<CellKey> q;
        q.push(start);
        while (!q.empty()) {
            CellKey curr = q.front();
            q.pop();
            auto dit = dependents_.find(curr);
            if (dit == dependents_.end()) continue;
            for (const auto& nxt : dit->second) {
                if (nxt == start) return true;
                if (visited.insert(nxt).second) q.push(nxt);
            }
        }
        return false;
    }

    // Scans formula arguments for A1:B5 ranges or standalone A1 coordinates
    [[nodiscard]] static std::vector<CellKey> extract_referenced_cells(std::string_view formula) {
        std::vector<CellKey> cells;
        const size_t open_p = formula.find('(');
        const size_t close_p = formula.rfind(')');
        if (open_p == std::string_view::npos || close_p == std::string_view::npos || close_p <= open_p) {
            return cells;
        }

        std::string_view args = formula.substr(open_p + 1, close_p - open_p - 1);
        size_t pos = 0;
        while (pos < args.size()) {
            size_t comma = args.find(',', pos);
            std::string_view part = (comma == std::string_view::npos)
                ? args.substr(pos)
                : args.substr(pos, comma - pos);

            if (auto rng = FormulaEvaluator::parse_range(part)) {
                for (uint32_t c = rng->start.col; c <= rng->end.col; ++c) {
                    for (size_t r = rng->start.row; r <= rng->end.row; ++r) {
                        cells.push_back(CellKey{c, r});
                    }
                }
            } else if (auto single = FormulaEvaluator::parse_cell_coord(part)) {
                cells.push_back(CellKey{single->col, single->row});
            }

            if (comma == std::string_view::npos) break;
            pos = comma + 1;
        }
        return cells;
    }

    std::unordered_map<CellKey, std::string, CellKeyHash> formulas_;
    std::unordered_map<CellKey, std::unordered_set<CellKey, CellKeyHash>, CellKeyHash> dependents_;
    std::unordered_map<CellKey, std::unordered_set<CellKey, CellKeyHash>, CellKeyHash> precedents_;
};

} // namespace bos::sheets
