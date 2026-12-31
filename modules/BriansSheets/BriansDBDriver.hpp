#pragma once
#include "ColumnStore.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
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

namespace bos::sheets {

using SQLFieldValue = std::variant<std::monostate, double, std::string>;

struct SQLResultTable {
    std::vector<std::string> column_names;
    std::vector<std::vector<SQLFieldValue>> rows;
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
                        else if (std::holds_alternative<double>(r[c])) s = number_text(std::get<double>(r[c]));
                    }
                    write_len_str(out, s);
                } else {
                    double v = std::numeric_limits<double>::quiet_NaN(); // NULL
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
                        if (!std::isnan(d)) table.rows[r][c] = d;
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
        const ParsedQuery pq = parse_select_query(sql);
        const SQLResultTable* left_tbl = resolve_table(pq.table_name, db_path);
        if (!left_tbl) return SQLResultTable{};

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

        for (const auto& group : pq.where) {
            for (const auto& test : group) {
                if (!find_col_index(working.column_names, test.column)) return SQLResultTable{}; // Unknown column
            }
        }
        std::vector<std::vector<SQLFieldValue>> filtered_rows;
        for (const auto& row : working.rows) {
            const bool keep = pq.where.empty() || std::any_of(pq.where.begin(), pq.where.end(), [&](const auto& group) {
                return std::all_of(group.begin(), group.end(), [&](const WhereTest& t) {
                    return matches_where(row[*find_col_index(working.column_names, t.column)], t.op, t.value);
                });
            });
            if (keep) filtered_rows.push_back(row);
        }

        // Sort before projecting, so that a column which is not selected can be used
        const auto source_order = pq.order_by_col.empty() ? std::nullopt : find_col_index(working.column_names, pq.order_by_col);
        if (source_order) sort_rows(filtered_rows, *source_order, pq.order_descending);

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
                const auto idx = find_col_index(working.column_names, item.column);
                if (!idx) return SQLResultTable{}; // Unknown column
                {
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

        if (has_agg && !pq.order_by_col.empty()) { // e.g. ORDER BY SUM(price) or its alias
            if (const auto i = find_col_index(out.column_names, pq.order_by_col)) sort_rows(out.rows, *i, pq.order_descending);
        }

        if (pq.has_limit && out.rows.size() > pq.limit) {
            out.rows.resize(pq.limit);
        }
        return out;
    }

private:
    enum class AggKind : uint8_t { None = 0, Count, Sum, Avg, Min, Max };

    struct SelectItem {
        AggKind agg{AggKind::None};
        std::string column;
        std::string alias;
    };

    struct WhereTest {
        std::string column;
        std::string op;
        std::string value;
    };

    struct ParsedQuery {
        bool select_all{false};
        std::vector<SelectItem> select_items;
        std::string table_name;
        std::string join_table;
        std::string join_left_col;
        std::string join_right_col;
        std::vector<std::vector<WhereTest>> where; // OR of ANDs
        std::string group_by_col;
        std::string order_by_col;
        bool order_descending{false};
        bool has_limit{false};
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
            // Cached per file and reread when the file changes
            std::error_code ec;
            const auto stamp = std::filesystem::last_write_time(resolved, ec);
            const std::string file_key = resolved.string() + "\n" + key;
            if (const auto hit = file_tables_.find(file_key); hit != file_tables_.end() && !ec && hit->second.stamp == stamp) {
                return &hit->second.table;
            }
            if (auto disk_tbl = read_binary_bdb_table(resolved, tbl_name)) {
                auto& slot = file_tables_[file_key];
                slot = CachedTable{stamp, std::move(*disk_tbl)};
                return &slot.table;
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
                if (!grouped_row_indices.contains(k)) group_keys.push_back(k);
                grouped_row_indices[k].push_back(r);
            }
        } else {
            group_keys.push_back("__ALL__");
            for (size_t r = 0; r < rows.size(); ++r) grouped_row_indices["__ALL__"].push_back(r);
        }

        for (const auto& gk : group_keys) {
            const auto& member_rows = grouped_row_indices[gk];
            std::vector<SQLFieldValue> out_row;
            out_row.reserve(pq.select_items.size());

            for (const auto& item : pq.select_items) {
                if (item.agg == AggKind::None) {
                    auto c_idx = find_col_index(col_names, item.column);
                    if (c_idx && !member_rows.empty()) out_row.push_back(rows[member_rows.front()][*c_idx]);
                    else out_row.emplace_back(std::monostate{});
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

    static std::string number_text(double v) {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%.15g", v);
        return buf;
    }

    static std::string field_to_key(const SQLFieldValue& v) {
        if (std::holds_alternative<std::string>(v)) return "S:" + std::get<std::string>(v);
        if (std::holds_alternative<double>(v)) return "N:" + number_text(std::get<double>(v));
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
        if (const size_t as = to_lower(token).rfind(" as "); as != std::string::npos) {
            item.alias = trim(std::string_view(token).substr(as + 4));
            token = trim(std::string_view(token).substr(0, as));
        }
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

        // Clause positions, ignoring keywords inside quoted text
        struct Clause { const char* word; size_t pos; };
        std::array<Clause, 6> clauses{{{" join ", 0}, {" on ", 0}, {" where ", 0}, {" group by ", 0}, {" order by ", 0}, {" limit ", 0}}};
        for (auto& c : clauses) c.pos = find_keyword(low, c.word, from_pos + 5);
        const auto body = [&](size_t i) -> std::string {
            if (clauses[i].pos == std::string::npos) return {};
            const size_t start = clauses[i].pos + std::strlen(clauses[i].word);
            size_t end = sql.size();
            for (const auto& c : clauses) if (c.pos != std::string::npos && c.pos > clauses[i].pos) end = std::min(end, c.pos);
            return start < end ? trim(sql.substr(start, end - start)) : std::string();
        };

        size_t table_end = sql.size();
        for (const auto& c : clauses) if (c.pos != std::string::npos) table_end = std::min(table_end, c.pos);
        const size_t after_from = from_pos + 6;
        pq.table_name = trim(sql.substr(after_from, table_end - after_from));
        if (pq.table_name.ends_with(';')) pq.table_name = trim(std::string_view(pq.table_name).substr(0, pq.table_name.size() - 1));

        pq.join_table = body(0);
        if (std::string on = body(1); !on.empty()) {
            if (const size_t eq = on.find('='); eq != std::string::npos) {
                pq.join_left_col = trim(std::string_view(on).substr(0, eq));
                pq.join_right_col = trim(std::string_view(on).substr(eq + 1));
            }
        }
        if (const std::string where = body(2); !where.empty()) {
            for (const auto& either : split_keyword(where, " or ")) {
                std::vector<WhereTest> group;
                for (const auto& test : split_keyword(either, " and ")) group.push_back(parse_test(test));
                pq.where.push_back(std::move(group));
            }
        }
        pq.group_by_col = body(3);
        if (std::string order = body(4); !order.empty()) {
            const std::string order_low = to_lower(order);
            pq.order_descending = order_low.ends_with(" desc");
            if (pq.order_descending) order.resize(order.size() - 5);
            else if (order_low.ends_with(" asc")) order.resize(order.size() - 4);
            pq.order_by_col = trim(order);
        }
        if (const std::string lim = body(5); !lim.empty()) {
            pq.has_limit = true;
            pq.limit = static_cast<size_t>(std::strtoull(lim.c_str(), nullptr, 10));
        }
        return pq;
    }

    // Position of `word` outside '...' text
    [[nodiscard]] static size_t find_keyword(std::string_view low, std::string_view word, size_t from) {
        bool quoted = false;
        for (size_t i = 0; i < low.size(); ++i) {
            if (low[i] == '\'') quoted = !quoted;
            else if (!quoted && i >= from && low.substr(i, word.size()) == word) return i;
        }
        return std::string::npos;
    }

    [[nodiscard]] static std::vector<std::string> split_keyword(const std::string& text, std::string_view word) {
        std::vector<std::string> out;
        const std::string low = to_lower(text);
        size_t start = 0;
        while (true) {
            const size_t hit = find_keyword(low, word, start);
            out.push_back(text.substr(start, hit == std::string::npos ? std::string::npos : hit - start));
            if (hit == std::string::npos) return out;
            start = hit + word.size();
        }
    }

    [[nodiscard]] static WhereTest parse_test(std::string_view expr) {
        WhereTest t;
        const size_t quote = expr.find('\'');
        for (size_t i = 0; i < std::min(quote, expr.size()); ++i) {
            for (const char* op : {">=", "<=", "!=", "<>", "=", ">", "<"}) {
                if (!expr.substr(i).starts_with(op)) continue;
                t.column = trim(expr.substr(0, i));
                t.op = std::string_view(op) == "<>" ? "!=" : op;
                t.value = trim(expr.substr(i + std::strlen(op)));
                if (t.value.size() >= 2 && t.value.front() == '\'' && t.value.back() == '\'') t.value = t.value.substr(1, t.value.size() - 2);
                return t;
            }
        }
        t.column = trim(expr); // No operator: an unknown column, so the query yields nothing
        return t;
    }

    [[nodiscard]] static bool matches_where(const SQLFieldValue& lhs, std::string_view op, const std::string& rhs) {
        int cmp = 0;
        if (std::holds_alternative<double>(lhs)) {
            char* end = nullptr;
            const double r = std::strtod(rhs.c_str(), &end);
            if (end == rhs.c_str() || *end != '\0') return op == "!=";
            const double l = std::get<double>(lhs);
            cmp = std::abs(l - r) < 1e-9 ? 0 : (l < r ? -1 : 1);
        } else if (std::holds_alternative<std::string>(lhs)) {
            const int c = std::get<std::string>(lhs).compare(rhs);
            cmp = c == 0 ? 0 : (c < 0 ? -1 : 1);
        } else {
            return false; // NULL matches nothing
        }
        return op == "=" ? cmp == 0 : op == "!=" ? cmp != 0 : op == ">" ? cmp > 0 : op == "<" ? cmp < 0 : op == ">=" ? cmp >= 0 : op == "<=" && cmp <= 0;
    }

    static void sort_rows(std::vector<std::vector<SQLFieldValue>>& rows, size_t col, bool descending) {
        const auto rank = [](const SQLFieldValue& v) { return v.index(); }; // NULL < numbers < text
        std::stable_sort(rows.begin(), rows.end(), [&](const auto& ra, const auto& rb) {
            const auto& a = descending ? rb[col] : ra[col];
            const auto& b = descending ? ra[col] : rb[col];
            if (rank(a) != rank(b)) return rank(a) < rank(b);
            return a < b;
        });
    }

    struct CachedTable {
        std::filesystem::file_time_type stamp;
        SQLResultTable table;
    };

    std::unordered_map<std::string, SQLResultTable> tables_;
    mutable std::unordered_map<std::string, CachedTable> file_tables_;
    std::filesystem::path search_dir_;
};

} // namespace bos::sheets
