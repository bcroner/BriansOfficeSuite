#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bos::sheets {

struct BDBTableSchema {
    std::string table_name;
    std::vector<std::string> columns;
    uint64_t estimated_rows{0};
};

struct BDBFileEntry {
    std::string filename;
    std::filesystem::path full_path;
    uint64_t byte_size{0};
    std::vector<BDBTableSchema> tables;
};

struct QueryBuilderSpec {
    std::string db_path{"materials.bdb"};
    std::string table_name;
    std::vector<std::string> selected_columns;
    std::string where_column;
    std::string where_op{">"};
    std::string where_value;
    uint32_t limit{0};
};

class BDBCatalog {
public:
    // Scans a directory (non-recursive) for all *.bdb database files and inspects their schemas
    [[nodiscard]] static std::vector<BDBFileEntry> scan_directory(const std::filesystem::path& dir) {
        std::vector<BDBFileEntry> results;
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
            return results;
        }

        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (entry.path().extension() != ".bdb") continue;

            BDBFileEntry info;
            info.filename = entry.path().filename().string();
            info.full_path = entry.path();
            info.byte_size = entry.file_size(ec);
            info.tables = inspect_bdb_schema(entry.path());
            results.push_back(std::move(info));
        }

        std::sort(results.begin(), results.end(),
                  [](const BDBFileEntry& a, const BDBFileEntry& b) { return a.filename < b.filename; });
        return results;
    }

    // Reads lightweight catalog header from a .bdb file (or provides default schema if empty/stub)
    [[nodiscard]] static std::vector<BDBTableSchema> inspect_bdb_schema(const std::filesystem::path& bdb_path) {
        std::ifstream in(bdb_path, std::ios::binary);
        if (!in) return {};

        // Check for optional BriansDB JSON/text catalog trailer or BDB1 header
        char magic[8] = {};
        in.read(magic, 8);
        if (in && std::memcmp(magic, "BDB_CAT1", 8) == 0) {
            uint32_t table_count = 0;
            in.read(reinterpret_cast<char*>(&table_count), 4);
            std::vector<BDBTableSchema> schemas;
            for (uint32_t t = 0; t < table_count && in; ++t) {
                BDBTableSchema ts;
                ts.table_name = read_len_str(in);
                uint32_t col_count = 0;
                in.read(reinterpret_cast<char*>(&col_count), 4);
                for (uint32_t c = 0; c < col_count && in; ++c) {
                    ts.columns.push_back(read_len_str(in));
                }
                in.read(reinterpret_cast<char*>(&ts.estimated_rows), 8);
                if (!ts.table_name.empty()) schemas.push_back(std::move(ts));
            }
            if (!schemas.empty()) return schemas;
        }

        // Fallback default table named after the file stem
        BDBTableSchema fallback;
        fallback.table_name = bdb_path.stem().string();
        fallback.columns = {"*"};
        return {fallback};
    }

    // Helper to write a compact BDB_CAT1 catalog header for testing or local .bdb files
    static bool write_catalog_stub(const std::filesystem::path& bdb_path,
                                   const std::vector<BDBTableSchema>& schemas) {
        std::ofstream out(bdb_path, std::ios::binary);
        if (!out) return false;
        out.write("BDB_CAT1", 8);
        const uint32_t t_count = static_cast<uint32_t>(schemas.size());
        out.write(reinterpret_cast<const char*>(&t_count), 4);
        for (const auto& ts : schemas) {
            write_len_str(out, ts.table_name);
            const uint32_t c_count = static_cast<uint32_t>(ts.columns.size());
            out.write(reinterpret_cast<const char*>(&c_count), 4);
            for (const auto& col : ts.columns) {
                write_len_str(out, col);
            }
            out.write(reinterpret_cast<const char*>(&ts.estimated_rows), 8);
        }
        return out.good();
    }

    // Builds a canonical =SQL("SELECT ... FROM ... WHERE ...", "file.bdb") formula string
    [[nodiscard]] static std::string build_sql_formula(const QueryBuilderSpec& spec) {
        if (spec.table_name.empty()) return {};

        std::string cols = "*";
        if (!spec.selected_columns.empty()) {
            cols.clear();
            for (size_t i = 0; i < spec.selected_columns.size(); ++i) {
                if (i > 0) cols += ", ";
                cols += spec.selected_columns[i];
            }
        }

        std::string sql = "SELECT " + cols + " FROM " + spec.table_name;
        if (!spec.where_column.empty() && !spec.where_value.empty()) {
            sql += " WHERE " + spec.where_column + " " + spec.where_op + " " + spec.where_value;
        }
        if (spec.limit > 0) {
            sql += " LIMIT " + std::to_string(spec.limit);
        }

        return "=SQL(\"" + sql + "\", \"" + spec.db_path + "\")";
    }

private:
    static void write_len_str(std::ostream& out, const std::string& s) {
        const uint32_t len = static_cast<uint32_t>(s.size());
        out.write(reinterpret_cast<const char*>(&len), 4);
        if (len > 0) out.write(s.data(), len);
    }

    static std::string read_len_str(std::istream& in) {
        uint32_t len = 0;
        in.read(reinterpret_cast<char*>(&len), 4);
        if (!in || len > 4096) return {};
        std::string s(len, '\0');
        if (len > 0) in.read(s.data(), len);
        return s;
    }
};

} // namespace bos::sheets
