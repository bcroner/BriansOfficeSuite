#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#if defined(BOS_HAS_BRIANSDB)
  #include <briansdb/database.hpp>
#endif

namespace bos::sheets {

using SQLFieldValue = std::variant<std::monostate, double, std::string>;

struct SQLResultTable {
    std::vector<std::string> column_names;
    std::vector<std::vector<SQLFieldValue>> rows;
};

struct SpillRegion {
    uint32_t start_col{0};
    size_t start_row{0};
    uint32_t col_count{0};
    size_t row_count{0};
};

class BriansDBDriver {
public:
    enum class BinaryColTag : uint8_t {
        Null    = 0,
        Float64 = 1,
        Int64   = 2,
        Utf8Str = 3
    };

    void register_table(std::string table_name, SQLResultTable table) {
        tables_[to_lower(table_name)] = std::move(table);
    }

    void set_search_directory(std::filesystem::path dir) {
        search_dir_ = std::move(dir);
    }

    static bool write_binary_bdb_file(const std::filesystem::path& bdb_path,
                                      const std::string& table_name,
                                      const SQLResultTable& table) {
        std::ofstream out(bdb_path, std::ios::binary);
        if (!out) return false;

        out.write("BDB_CAT1", 8);
        const uint32_t t_count = 1;
        out.write(reinterpret_cast<const char*>(&t_count), 4);
        write_len_str(out, table_name);

        const uint32_t c_count = static_cast<uint32_t>(table.column_names.size());
        out.write(reinterpret_cast<const char*>(&c_count), 4);
        for (const auto& col : table.column_names) {
            write_len_str(out, col);
        }
        const uint64_t r_count = static_cast<uint64_t>(table.rows.size());
        out.write(reinterpret_cast<const char*>(&r_count), 8);

        out.write("BDB_TBL1", 8);
        write_len_str(out, table_name);
        out.write(reinterpret_cast<const char*>(&c_count), 4);
        const uint32_t row_u32 = static_cast<uint32_t>(table.rows.size());
        out.write(reinterpret_cast<const char*>(&row_u32), 4);

        for (uint32_t c = 0; c < c_count; ++c) {
            write_len_str(out, table.column_names[c]);
            BinaryColTag tag = BinaryColTag::Float64;
            for (const auto& r : table.rows) {
                if (c < r.size() && std::holds_alternative<std::string>(r[c])) {
                    tag = BinaryColTag::Utf8Str;
                    break;
                }
            }
            const uint8_t tag_byte = static_cast<uint8_t>(tag);
            out.write(reinterpret_cast<const char*>(&tag_byte), 1);

            for (const auto& r : table.rows) {
                if (tag == BinaryColTag::Utf8Str) {
                    std::string s;
                    if (c < r.size()) {
                        if (std::holds_alternative<std::string>(r[c])) s = std::get<std::string>(r[c]);
                        else if (std::holds_alternative<double>(r[c])) s = std::to_string(std::get<double>(r[c]));
                    }
                    write_len_str(out, s);
                } else {
                    double v = 0.0;
                    if (c < r.size() && std::holds_alternative<double>(r[c])) {
                        v = std::get<double>(r[c]);
                    }
                    out.write(reinterpret_cast<const char*>(&v), 8);
                }
            }
        }
        return out.good();
    }

    [[nodiscard]] static std::optional<SQLResultTable> read_binary_bdb_table(
        const std::filesystem::path& bdb_path,
        std::string_view target_table = "") {
        std::ifstream in(bdb_path, std::ios::binary);
        if (!in) return std::nullopt;

        char magic[8] = {};
        in.read(magic, 8);
        if (!in) return std::nullopt;

        if (std::memcmp(magic, "BDB_CAT1", 8) == 0) {
            uint32_t cat_tables = 0;
            in.read(reinterpret_cast<char*>(&cat_tables), 4);
            for (uint32_t t = 0; t < cat_tables && in; ++t) {
                (void)read_len_str(in);
                uint32_t cols = 0;
                in.read(reinterpret_cast<char*>(&cols), 4);
                for (uint32_t c = 0; c < cols && in; ++c) (void)read_len_str(in);
                in.seekg(8, std::ios::cur);
            }
            in.read(magic, 8);
            if (!in) return std::nullopt;
        }

        if (std::memcmp(magic, "BDB_TBL1", 8) != 0) return std::nullopt;

        const std::string desired_lower = to_lower(target_table);
        while (in && in.peek() != std::char_traits<char>::eof()) {
            const std::string tbl_name = read_len_str(in);
            uint32_t col_count = 0;
            uint32_t row_count = 0;
            in.read(reinterpret_cast<char*>(&col_count), 4);
            in.read(reinterpret_cast<char*>(&row_count), 4);
            if (!in || col_count > 1024 || row_count > 10000000) return std::nullopt;

            SQLResultTable table;
            table.column_names.resize(col_count);
            table.rows.resize(row_count, std::vector<SQLFieldValue>(col_count));

            for (uint32_t c = 0; c < col_count; ++c) {
                table.column_names[c] = read_len_str(in);
                uint8_t tag_byte = 0;
                in.read(reinterpret_cast<char*>(&tag_byte), 1);
                const auto tag = static_cast<BinaryColTag>(tag_byte);

                for (uint32_t r = 0; r < row_count; ++r) {
                    if (tag == BinaryColTag::Float64) {
                        double d = 0.0;
                        in.read(reinterpret_cast<char*>(&d), 8);
                        table.rows[r][c] = d;
                    } else if (tag == BinaryColTag::Int64) {
                        int64_t iv = 0;
                        in.read(reinterpret_cast<char*>(&iv), 8);
                        table.rows[r][c] = static_cast<double>(iv);
                    } else if (tag == BinaryColTag::Utf8Str) {
                        table.rows[r][c] = read_len_str(in);
                    } else {
                        table.rows[r][c] = std::monostate{};
                    }
                }
            }
            if (desired_lower.empty() || to_lower(tbl_name) == desired_lower) return table;
        }
        return std::nullopt;
    }

    [[nodiscard]] SQLResultTable execute_query(std::string_view sql, std::string_view db_path = "") const {
#if defined(BOS_HAS_BRIANSDB)
        if (!db_path.empty() && std::filesystem::exists(db_path)) {
            briansdb::Database db(std::string(db_path), briansdb::OpenMode::ReadOnly);
            if (db.is_open()) {
                auto native_res = db.query(std::string(sql));
                if (native_res.ok()) {
                    SQLResultTable out;
                    out.column_names = native_res.columns();
                    for (const auto& row : native_res.rows()) {
                        std::vector<SQLFieldValue> r;
                        r.reserve(row.size());
                        for (const auto& field : row) {
                            if (field.is_number()) r.emplace_back(field.as_double());
                            else if (field.is_string()) r.emplace_back(field.as_string());
                            else r.emplace_back(std::monostate{});
                        }
                        out.rows.push_back(std::move(r));
                    }
                    return out;
                }
            }
        }
#endif

        const ParsedQuery pq = parse_select_query(sql);
        const SQLResultTable* left_tbl = resolve_table(pq.table_name, db_path);
        if (!left_tbl) return SQLResultTable{};

        // Build working dataset (either single table or INNER JOIN combined table)
        SQLResultTable working;
        if (!pq.join_table.empty()) {
            const SQLResultTable* right_tbl = resolve_table(pq.join_table, db_path);
            if (!right_tbl) return SQLResultTable{};

            for (const auto& c : left_tbl->column_names) {
                working.column_names.push_back(pq.table_name + "." + c);
            }
            for (const auto& c : right_tbl->column_names) {
                working.column_names.push_back(pq.join_table + "." + c);
            }

            const auto l_key = find_col_index(working.column_names, pq.join_left_col);
            const auto r_key = find_col_index(working.column_names, pq.join_right_col);
            if (!l_key || !r_key) return SQLResultTable{};

            for (const auto& lrow : left_tbl->rows) {
                for (const auto& rrow : right_tbl->rows) {
                    std::vector<SQLFieldValue> merged;
                    merged.reserve(lrow.size() + rrow.size());
                    merged.insert(merged.end(), lrow.begin(), lrow.end());
                    merged.insert(merged.end(), rrow.begin(), rrow.end());
                    if (fields_equal(merged[*l_key], merged[*r_key])) {
                        working.rows.push_back(std::move(merged));
                    }
                }
            }
        } else {
            working = *left_tbl;
        }

        // Apply WHERE filter
        std::vector<std::vector<SQLFieldValue>> filtered_rows;
        std::optional<size_t> where_idx;
        if (!pq.where_col.empty()) {
            where_idx = find_col_index(working.column_names, pq.where_col);
        }
        for (const auto& row : working.rows) {
            if (where_idx && *where_idx < row.size()) {
                if (!matches_where(row[*where_idx], pq.where_op, pq.where_val)) continue;
            }
            filtered_rows.push_back(row);
        }

        // Check if query uses Aggregate functions (SUM, COUNT, AVG, MIN, MAX) or GROUP BY
        bool has_agg = !pq.group_by_col.empty();
        for (const auto& item : pq.select_items) {
            if (item.agg != AggKind::None) has_agg = true;
        }

        SQLResultTable out;
        if (has_agg) {
            out = execute_grouped_aggregates(working.column_names, filtered_rows, pq);
        } else if (pq.select_all) {
            out.column_names = working.column_names;
            out.rows = std::move(filtered_rows);
        } else {
            std::vector<size_t> proj_indices;
            for (const auto& item : pq.select_items) {
                if (auto idx = find_col_index(working.column_names, item.column)) {
                    proj_indices.push_back(*idx);
                    out.column_names.push_back(item.alias.empty() ? working.column_names[*idx] : item.alias);
                }
            }
            for (const auto& row : filtered_rows) {
                std::vector<SQLFieldValue> projected;
                projected.reserve(proj_indices.size());
                for (size_t idx : proj_indices) {
                    projected.push_back(idx < row.size() ? row[idx] : SQLFieldValue{std::monostate{}});
                }
                out.rows.push_back(std::move(projected));
            }
        }

        if (pq.limit > 0 && out.rows.size() > pq.limit) {
            out.rows.resize(pq.limit);
        }
        return out;
    }

    bool evaluate_formula_cell(ColumnStore& store,
                               uint32_t anchor_col,
                               size_t anchor_row,
                               std::string_view formula,
                               SpillRegion& out_spill) const {
        auto parsed = parse_sql_formula(formula);
        if (!parsed) return false;

        SQLResultTable res = execute_query(parsed->first, parsed->second);
        out_spill.start_col = anchor_col;
        out_spill.start_row = anchor_row;
        out_spill.col_count = static_cast<uint32_t>(res.column_names.size());
        out_spill.row_count = res.rows.size() + (res.column_names.empty() ? 0 : 1);

        if (res.column_names.empty()) return false;

        for (uint32_t c = 0; c < res.column_names.size(); ++c) {
            store.set_string(anchor_col + c, anchor_row, res.column_names[c]);
        }

        for (size_t r = 0; r < res.rows.size(); ++r) {
            for (uint32_t c = 0; c < res.rows[r].size(); ++c) {
                const auto& cell = res.rows[r][c];
                if (std::holds_alternative<double>(cell)) {
                    store.set_number(anchor_col + c, anchor_row + 1 + r, std::get<double>(cell));
                } else if (std::holds_alternative<std::string>(cell)) {
                    store.set_string(anchor_col + c, anchor_row + 1 + r, std::get<std::string>(cell));
                }
            }
        }
        return true;
    }

    [[nodiscard]] static std::optional<std::pair<std::string, std::string>> parse_sql_formula(std::string_view expr) {
        while (!expr.empty() && std::isspace(static_cast<unsigned char>(expr.front()))) expr.remove_prefix(1);
        if (!expr.starts_with("=SQL(") && !expr.starts_with("=sql(")) return std::nullopt;

        const size_t q1 = expr.find('"');
        if (q1 == std::string_view::npos) return std::nullopt;
        const size_t q2 = expr.find('"', q1 + 1);
        if (q2 == std::string_view::npos) return std::nullopt;

        std::string sql(expr.substr(q1 + 1, q2 - q1 - 1));
        std::string db_path;

        const size_t q3 = expr.find('"', q2 + 1);
        if (q3 != std::string_view::npos) {
            const size_t q4 = expr.find('"', q3 + 1);
            if (q4 != std::string_view::npos) {
                db_path = std::string(expr.substr(q3 + 1, q4 - q3 - 1));
            }
        }
        return std::make_pair(std::move(sql), std::move(db_path));
    }
        if (limit_pos != std::string::npos) table_end = std::min(table_end, limit_pos);
        pq.table_name = trim(sql.substr(after_from, table_end - after_from));

        if (join_pos != std::string::npos) {
            const size_t j_start = join_pos + 6;
            const size_t on_pos = low.find(" on ", j_start);
            if (on_pos != std::string::npos) {
                pq.join_table = trim(sql.substr(j_start, on_pos - j_start));
                size_t on_end = sql.size();
                if (where_pos != std::string::npos) on_end = std::min(on_end, where_pos);
                if (group_pos != std::string::npos) on_end = std::min(on_end, group_pos);
                if (limit_pos != std::string::npos) on_end = std::min(on_end, limit_pos);
                std::string_view on_expr = sql.substr(on_pos + 4, on_end - (on_pos + 4));
                const size_t eq_pos = on_expr.find('=');
                if (eq_pos != std::string_view::npos) {
                    pq.join_left_col  = trim(on_expr.substr(0, eq_pos));
                    pq.join_right_col = trim(on_expr.substr(eq_pos + 1));
                }
            }
        }

        if (where_pos != std::string::npos) {
            const size_t w_start = where_pos + 7;
            size_t w_end = sql.size();
            if (group_pos != std::string::npos && group_pos > w_start) w_end = std::min(w_end, group_pos);
            if (limit_pos != std::string::npos && limit_pos > w_start) w_end = std::min(w_end, limit_pos);
            std::string_view w_expr = sql.substr(w_start, w_end - w_start);
            const std::array<const char*, 6> ops = {">=", "<=", "!=", "=", ">", "<"};
            for (const char* op : ops) {
                size_t op_pos = w_expr.find(op);
                if (op_pos != std::string::npos) {
                    pq.where_col = trim(w_expr.substr(0, op_pos));
                    pq.where_op = op;
                    pq.where_val = trim(w_expr.substr(op_pos + std::strlen(op)));
                    if (pq.where_val.size() >= 2 && pq.where_val.front() == '\'' && pq.where_val.back() == '\'') {
                        pq.where_val = pq.where_val.substr(1, pq.where_val.size() - 2);
                    }
                    break;
                }
            }
        }

        if (group_pos != std::string::npos) {
            const size_t g_start = group_pos + 10;
            const size_t g_end = (limit_pos != std::string::npos && limit_pos > g_start) ? limit_pos : sql.size();
            pq.group_by_col = trim(sql.substr(g_start, g_end - g_start));
        }

        if (limit_pos != std::string::npos) {
            std::string lim_str = trim(sql.substr(limit_pos + 7));
            pq.limit = static_cast<size_t>(std::strtoull(lim_str.c_str(), nullptr, 10));
        }
        return pq;
    }

    [[nodiscard]] static bool matches_where(const SQLFieldValue& lhs, std::string_view op, std::string_view rhs) {
        if (std::holds_alternative<double>(lhs)) {
            char* end_p = nullptr;
            const double r_num = std::strtod(std::string(rhs).c_str(), &end_p);
            if (end_p == rhs.data()) return false;
            const double l_num = std::get<double>(lhs);
            if (op == ">")  return l_num > r_num;
            if (op == "<")  return l_num < r_num;
            if (op == ">=") return l_num >= r_num;
            if (op == "<=") return l_num <= r_num;
            if (op == "=")  return std::abs(l_num - r_num) < 1e-9;
            if (op == "!=") return std::abs(l_num - r_num) >= 1e-9;
        } else if (std::holds_alternative<std::string>(lhs)) {
            const std::string& l_str = std::get<std::string>(lhs);
            if (op == "=")  return l_str == rhs;
            if (op == "!=") return l_str != rhs;
        }
        return false;
    }

    mutable std::unordered_map<std::string, SQLResultTable> tables_;
    std::filesystem::path search_dir_;
};

} // namespace bos::sheets
private:
    enum class AggKind : uint8_t { None = 0, Count, Sum, Avg, Min, Max };

    struct SelectItem {
        AggKind agg{AggKind::None};
        std::string column;
        std::string alias;
    };

    struct ParsedQuery {
        bool select_all{false};
        std::vector<SelectItem> select_items;
        std::string table_name;
        std::string join_table;
        std::string join_left_col;
        std::string join_right_col;
        std::string where_col;
        std::string where_op;
        std::string where_val;
        std::string group_by_col;
        size_t limit{0};
    };

    const SQLResultTable* resolve_table(std::string_view tbl_name, std::string_view db_path) const {
        const std::string key = to_lower(tbl_name);
        auto it = tables_.find(key);
        if (it != tables_.end()) return &it->second;

        if (!db_path.empty()) {
            std::filesystem::path resolved(db_path);
            if (!std::filesystem::exists(resolved) && !search_dir_.empty()) {
                resolved = search_dir_ / resolved.filename();
            }
            if (auto disk_tbl = read_binary_bdb_table(resolved, tbl_name)) {
                auto [ins_it, _] = tables_.emplace(key, std::move(*disk_tbl));
                return &ins_it->second;
            }
        }
        return nullptr;
    }

    static SQLResultTable execute_grouped_aggregates(
        const std::vector<std::string>& col_names,
        const std::vector<std::vector<SQLFieldValue>>& rows,
        const ParsedQuery& pq) {
        SQLResultTable out;
        for (const auto& item : pq.select_items) {
            out.column_names.push_back(item.alias);
        }

        std::optional<size_t> grp_idx;
        if (!pq.group_by_col.empty()) {
            grp_idx = find_col_index(col_names, pq.group_by_col);
        }

        std::vector<std::string> group_keys;
        std::unordered_map<std::string, std::vector<size_t>> grouped_row_indices;

        if (grp_idx) {
            for (size_t r = 0; r < rows.size(); ++r) {
                std::string k = field_to_key(rows[r][*grp_idx]);
                if (!grouped_row_indices.contains(k)) {
                    group_keys.push_back(k);
                }
                grouped_row_indices[k].push_back(r);
            }
        } else {
            group_keys.push_back("__ALL__");
            for (size_t r = 0; r < rows.size(); ++r) {
                grouped_row_indices["__ALL__"].push_back(r);
            }
        }

        for (const auto& gk : group_keys) {
            const auto& member_rows = grouped_row_indices[gk];
            std::vector<SQLFieldValue> out_row;
            out_row.reserve(pq.select_items.size());

            for (const auto& item : pq.select_items) {
                if (item.agg == AggKind::None) {
                    auto c_idx = find_col_index(col_names, item.column);
                    if (c_idx && !member_rows.empty()) {
                        out_row.push_back(rows[member_rows.front()][*c_idx]);
                    } else {
                        out_row.emplace_back(std::monostate{});
                    }
                } else if (item.agg == AggKind::Count && item.column == "*") {
                    out_row.emplace_back(static_cast<double>(member_rows.size()));
                } else {
                    auto c_idx = find_col_index(col_names, item.column);
                    double sum = 0.0;
                    double min_v = std::numeric_limits<double>::infinity();
                    double max_v = -std::numeric_limits<double>::infinity();
                    size_t valid_n = 0;

                    if (c_idx) {
                        for (size_t r_idx : member_rows) {
                            const auto& cell = rows[r_idx][*c_idx];
                            if (!std::holds_alternative<std::monostate>(cell)) {
                                ++valid_n;
                                if (std::holds_alternative<double>(cell)) {
                                    const double v = std::get<double>(cell);
                                    sum += v;
                                    min_v = std::min(min_v, v);
                                    max_v = std::max(max_v, v);
                                }
                            }
                        }
                    }

                    if (item.agg == AggKind::Count) out_row.emplace_back(static_cast<double>(valid_n));
                    else if (item.agg == AggKind::Sum) out_row.emplace_back(sum);
                    else if (item.agg == AggKind::Avg) out_row.emplace_back(valid_n > 0 ? (sum / static_cast<double>(valid_n)) : 0.0);
                    else if (item.agg == AggKind::Min) out_row.emplace_back(valid_n > 0 ? min_v : 0.0);
                    else if (item.agg == AggKind::Max) out_row.emplace_back(valid_n > 0 ? max_v : 0.0);
                }
            }
            out.rows.push_back(std::move(out_row));
        }

        return out;
    }

    static std::string field_to_key(const SQLFieldValue& v) {
        if (std::holds_alternative<std::string>(v)) return "S:" + std::get<std::string>(v);
        if (std::holds_alternative<double>(v)) return "N:" + std::to_string(std::get<double>(v));
        return "NULL";
    }

    static bool fields_equal(const SQLFieldValue& a, const SQLFieldValue& b) {
        if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
            return std::abs(std::get<double>(a) - std::get<double>(b)) < 1e-9;
        }
        if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
            return std::get<std::string>(a) == std::get<std::string>(b);
        }
        return false;
    }

    static void write_len_str(std::ostream& out, const std::string& s) {
        const uint32_t len = static_cast<uint32_t>(s.size());
        out.write(reinterpret_cast<const char*>(&len), 4);
        if (len > 0) out.write(s.data(), len);
    }

    static std::string read_len_str(std::istream& in) {
        uint32_t len = 0;
        in.read(reinterpret_cast<char*>(&len), 4);
        if (!in || len > 65536) return {};
        std::string s(len, '\0');
        if (len > 0) in.read(s.data(), len);
        return s;
    }

    [[nodiscard]] static std::string to_lower(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    [[nodiscard]] static std::string trim(std::string_view sv) {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return std::string(sv);
    }

    [[nodiscard]] static std::optional<size_t> find_col_index(const std::vector<std::string>& cols, std::string_view target) {
        const std::string t_low = to_lower(trim(target));
        for (size_t i = 0; i < cols.size(); ++i) {
            const std::string c_low = to_lower(cols[i]);
            if (c_low == t_low) return i;
            const size_t dot = c_low.find('.');
            if (dot != std::string::npos && c_low.substr(dot + 1) == t_low) return i;
        }
        return std::nullopt;
    }

    [[nodiscard]] static SelectItem parse_select_item(std::string_view raw) {
        std::string token = trim(raw);
        SelectItem item;
        item.alias = token;

        const std::string low = to_lower(token);
        const size_t open_p = low.find('(');
        const size_t close_p = low.rfind(')');
        if (open_p != std::string::npos && close_p != std::string::npos && close_p > open_p) {
            const std::string fn = trim(low.substr(0, open_p));
            item.column = trim(token.substr(open_p + 1, close_p - open_p - 1));
            if (fn == "count") item.agg = AggKind::Count;
            else if (fn == "sum") item.agg = AggKind::Sum;
            else if (fn == "avg") item.agg = AggKind::Avg;
            else if (fn == "min") item.agg = AggKind::Min;
            else if (fn == "max") item.agg = AggKind::Max;
        } else {
            item.column = token;
        }
        return item;
    }

    [[nodiscard]] static ParsedQuery parse_select_query(std::string_view sql) {
        ParsedQuery pq;
        const std::string low = to_lower(sql);
        const size_t sel_pos = low.find("select ");
        const size_t from_pos = low.find(" from ");
        if (sel_pos == std::string::npos || from_pos == std::string::npos || from_pos <= sel_pos + 7) return pq;

        std::string cols_part = trim(sql.substr(sel_pos + 7, from_pos - (sel_pos + 7)));
        if (cols_part == "*") {
            pq.select_all = true;
        } else {
            std::stringstream ss(cols_part);
            std::string chunk;
            while (std::getline(ss, chunk, ',')) {
                if (!trim(chunk).empty()) pq.select_items.push_back(parse_select_item(chunk));
            }
        }

        const size_t after_from = from_pos + 6;
        const size_t join_pos  = low.find(" join ", after_from);
        const size_t where_pos = low.find(" where ", after_from);
        const size_t group_pos = low.find(" group by ", after_from);
        const size_t limit_pos = low.find(" limit ", after_from);

        size_t table_end = sql.size();
        if (join_pos  != std::string::npos) table_end = std::min(table_end, join_pos);
        if (where_pos != std::string::npos) table_end = std::min(table_end, where_pos);
        if (group_pos != std::string::npos) table_end = std::min(table_end, group_pos);
        if (limit_pos != std::string::npos) table_end = std::min(table_end, limit_pos);
        pq.table_name = trim(sql.substr(after_from, table_end - after_from));

        if (join_pos != std::string::npos) {
            const size_t j_start = join_pos + 6;
            const size_t on_pos = low.find(" on ", j_start);
            if (on_pos != std::string::npos) {
                pq.join_table = trim(sql.substr(j_start, on_pos - j_start));
                size_t on_end = sql.size();
                if (where_pos != std::string::npos) on_end = std::min(on_end, where_pos);
                if (group_pos != std::string::npos) on_end = std::min(on_end, group_pos);
                if (limit_pos != std::string::npos) on_end = std::min(on_end, limit_pos);
                std::string_view on_expr = sql.substr(on_pos + 4, on_end - (on_pos + 4));
                const size_t eq_pos = on_expr.find('=');
                if (eq_pos != std::string_view::npos) {
                    pq.join_left_col  = trim(on_expr.substr(0, eq_pos));
                    pq.join_right_col = trim(on_expr.substr(eq_pos + 1));
                }
            }
        }

        if (where_pos != std::string::npos) {
            const size_t w_start = where_pos + 7;
            size_t w_end = sql.size();
            if (group_pos != std::string::npos && group_pos > w_start) w_end = std::min(w_end, group_pos);
            if (limit_pos != std::string::npos && limit_pos > w_start) w_end = std::min(w_end, limit_pos);
            std::string_view w_expr = sql.substr(w_start, w_end - w_start);
            const std::array<const char*, 6> ops = {">=", "<=", "!=", "=", ">", "<"};
            for (const char* op : ops) {
                size_t op_pos = w_expr.find(op);
                if (op_pos != std::string::npos) {
                    pq.where_col = trim(w_expr.substr(0, op_pos));
                    pq.where_op = op;
                    pq.where_val = trim(w_expr.substr(op_pos + std::strlen(op)));
                    if (pq.where_val.size() >= 2 && pq.where_val.front() == '\'' && pq.where_val.back() == '\'') {
                        pq.where_val = pq.where_val.substr(1, pq.where_val.size() - 2);
                    }
                    break;
                }
            }
        }

        if (group_pos != std::string::npos) {
            const size_t g_start = group_pos + 10;
            const size_t g_end = (limit_pos != std::string::npos && limit_pos > g_start) ? limit_pos : sql.size();
            pq.group_by_col = trim(sql.substr(g_start, g_end - g_start));
        }

        if (limit_pos != std::string::npos) {
            std::string lim_str = trim(sql.substr(limit_pos + 7));
            pq.limit = static_cast<size_t>(std::strtoull(lim_str.c_str(), nullptr, 10));
        }
        return pq;
    }

    [[nodiscard]] static bool matches_where(const SQLFieldValue& lhs, std::string_view op, std::string_view rhs) {
        if (std::holds_alternative<double>(lhs)) {
            char* end_p = nullptr;
            const double r_num = std::strtod(std::string(rhs).c_str(), &end_p);
            if (end_p == rhs.data()) return false;
            const double l_num = std::get<double>(lhs);
            if (op == ">")  return l_num > r_num;
            if (op == "<")  return l_num < r_num;
            if (op == ">=") return l_num >= r_num;
            if (op == "<=") return l_num <= r_num;
            if (op == "=")  return std::abs(l_num - r_num) < 1e-9;
            if (op == "!=") return std::abs(l_num - r_num) >= 1e-9;
        } else if (std::holds_alternative<std::string>(lhs)) {
            const std::string& l_str = std::get<std::string>(lhs);
            if (op == "=")  return l_str == rhs;
            if (op == "!=") return l_str != rhs;
        }
        return false;
    }

    mutable std::unordered_map<std::string, SQLResultTable> tables_;
    std::filesystem::path search_dir_;
};

} // namespace bos::sheets
