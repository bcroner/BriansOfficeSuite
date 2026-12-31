#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#if defined(BOS_HAS_ZLIB)
  #include <zlib.h>
#endif

namespace bos::core {

struct ZipEntry {
    std::string filename;
    uint16_t compression_method{0};
    uint32_t compressed_size{0};
    uint32_t uncompressed_size{0};
    uint32_t local_header_offset{0};
};

class ZipArchiveReader {
public:
    static constexpr uint32_t kMaxEntryBytes = 512U << 20U;

    bool open(const std::filesystem::path& zip_path) {
        std::ifstream in(zip_path, std::ios::binary | std::ios::ate);
        if (!in) return false;
        const auto file_size = static_cast<size_t>(in.tellg());
        if (file_size < 22) return false;

        archive_bytes_.resize(file_size);
        in.seekg(0, std::ios::beg);
        in.read(reinterpret_cast<char*>(archive_bytes_.data()), static_cast<std::streamsize>(file_size));
        if (!in) return false;

        return parse_central_directory();
    }

    bool open_buffer(std::vector<uint8_t> raw_zip) {
        archive_bytes_ = std::move(raw_zip);
        if (archive_bytes_.size() < 22) return false;
        return parse_central_directory();
    }

    [[nodiscard]] bool has_entry(const std::string& name) const {
        return entries_.contains(name);
    }

    [[nodiscard]] std::vector<std::string> list_entries() const {
        std::vector<std::string> names;
        names.reserve(entries_.size());
        for (const auto& [k, _] : entries_) names.push_back(k);
        return names;
    }

    [[nodiscard]] std::vector<uint8_t> extract_bytes(const std::string& name) const {
        auto it = entries_.find(name);
        if (it == entries_.end()) return {};
        const ZipEntry& entry = it->second;

        const size_t lfh = entry.local_header_offset;
        if (lfh + 30 > archive_bytes_.size()) return {};
        if (read_u32(lfh) != 0x04034B50U) return {};

        const uint16_t name_len = read_u16(lfh + 26);
        const uint16_t extra_len = read_u16(lfh + 28);
        const size_t data_offset = lfh + 30 + name_len + extra_len;
        if (data_offset + entry.compressed_size > archive_bytes_.size()) return {};

        if (entry.compression_method == 0) {
            return std::vector<uint8_t>(
                archive_bytes_.begin() + static_cast<ptrdiff_t>(data_offset),
                archive_bytes_.begin() + static_cast<ptrdiff_t>(data_offset + entry.compressed_size)
            );
        }

        if (entry.compression_method == 8) {
#if defined(BOS_HAS_ZLIB)
            if (entry.uncompressed_size > kMaxEntryBytes || entry.uncompressed_size / 1100 > entry.compressed_size) return {}; // Not a plausible deflate ratio
            std::vector<uint8_t> out(entry.uncompressed_size);
            z_stream strm{};
            strm.next_in = const_cast<Bytef*>(archive_bytes_.data() + data_offset);
            strm.avail_in = entry.compressed_size;
            strm.next_out = out.data();
            strm.avail_out = entry.uncompressed_size;

            if (inflateInit2(&strm, -MAX_WBITS) != Z_OK) return {};
            const int ret = inflate(&strm, Z_FINISH);
            inflateEnd(&strm);
            if (ret != Z_STREAM_END) return {};
            out.resize(strm.total_out);
            return out;
#endif
        }
        return {};
    }

    [[nodiscard]] std::string extract_string(const std::string& name) const {
        auto bytes = extract_bytes(name);
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

private:
    [[nodiscard]] uint16_t read_u16(size_t off) const noexcept {
        uint16_t v = 0;
        std::memcpy(&v, archive_bytes_.data() + off, 2);
        return v;
    }

    [[nodiscard]] uint32_t read_u32(size_t off) const noexcept {
        uint32_t v = 0;
        std::memcpy(&v, archive_bytes_.data() + off, 4);
        return v;
    }

    bool parse_central_directory() {
        entries_.clear();
        const size_t min_search = (archive_bytes_.size() > 65557) ? (archive_bytes_.size() - 65557) : 0;
        size_t eocd_pos = std::string::npos;

        for (size_t i = archive_bytes_.size() - 22; ; --i) {
            if (read_u32(i) == 0x06054B50U) {
                eocd_pos = i;
                break;
            }
            if (i == min_search) break;
        }
        if (eocd_pos == std::string::npos) return false;

        const uint16_t total_entries = read_u16(eocd_pos + 10);
        const uint32_t cd_offset = read_u32(eocd_pos + 16);
        size_t pos = cd_offset;

        for (uint16_t idx = 0; idx < total_entries; ++idx) {
            if (pos + 46 > archive_bytes_.size() || read_u32(pos) != 0x02014B50U) return false;
            ZipEntry entry;
            entry.compression_method = read_u16(pos + 10);
            entry.compressed_size = read_u32(pos + 20);
            entry.uncompressed_size = read_u32(pos + 24);
            const uint16_t fname_len = read_u16(pos + 28);
            const uint16_t extra_len = read_u16(pos + 30);
            const uint16_t comment_len = read_u16(pos + 32);
            entry.local_header_offset = read_u32(pos + 42);

            if (pos + 46 + fname_len > archive_bytes_.size()) return false;
            entry.filename.assign(reinterpret_cast<const char*>(archive_bytes_.data() + pos + 46), fname_len);
            entries_[entry.filename] = entry;
            pos += 46 + fname_len + extra_len + comment_len;
        }
        return true;
    }

    std::vector<uint8_t> archive_bytes_;
    std::unordered_map<std::string, ZipEntry> entries_;
};

} // namespace bos::core
