#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#if __has_include(<zlib.h>)
  #include <zlib.h>
  #define BOS_WRITER_HAS_ZLIB 1
#endif

namespace bos::core {

class ZipArchiveWriter {
public:
    void add_file(std::string filename, std::string_view content, bool compress = true) {
        std::vector<uint8_t> raw(content.begin(), content.end());
        add_file_bytes(std::move(filename), raw, compress);
    }

    void add_file_bytes(std::string filename, const std::vector<uint8_t>& raw, bool compress = true) {
        const uint32_t crc = compute_crc32(raw);
        uint16_t method = 0;
        std::vector<uint8_t> payload = raw;

#if defined(BOS_WRITER_HAS_ZLIB)
        if (compress && raw.size() > 32) {
            uLongf bound = compressBound(static_cast<uLong>(raw.size()));
            std::vector<uint8_t> deflated(bound);
            z_stream strm{};
            strm.next_in = const_cast<Bytef*>(raw.data());
            strm.avail_in = static_cast<uInt>(raw.size());
            strm.next_out = deflated.data();
            strm.avail_out = static_cast<uInt>(deflated.size());

            if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
                if (deflate(&strm, Z_FINISH) == Z_STREAM_END && strm.total_out < raw.size()) {
                    deflated.resize(strm.total_out);
                    payload = std::move(deflated);
                    method = 8;
                }
                deflateEnd(&strm);
            }
        }
#else
        (void)compress;
#endif

        const uint32_t local_offset = static_cast<uint32_t>(buffer_.size());
        append_u32(0x04034B50U);
        append_u16(20);
        append_u16(0);
        append_u16(method);
        append_u16(0);
        append_u16(0);
        append_u32(crc);
        append_u32(static_cast<uint32_t>(payload.size()));
        append_u32(static_cast<uint32_t>(raw.size()));
        append_u16(static_cast<uint16_t>(filename.size()));
        append_u16(0);
        buffer_.insert(buffer_.end(), filename.begin(), filename.end());
        buffer_.insert(buffer_.end(), payload.begin(), payload.end());

        central_dir_.push_back(CDEntry{
            std::move(filename),
            method,
            crc,
            static_cast<uint32_t>(payload.size()),
            static_cast<uint32_t>(raw.size()),
            local_offset
        });
    }

    [[nodiscard]] std::vector<uint8_t> finalize() {
        const uint32_t cd_offset = static_cast<uint32_t>(buffer_.size());
        for (const auto& e : central_dir_) {
            append_u32(0x02014B50U);
            append_u16(20);
            append_u16(20);
            append_u16(0);
            append_u16(e.method);
            append_u16(0);
            append_u16(0);
            append_u32(e.crc);
            append_u32(e.comp_size);
            append_u32(e.uncomp_size);
            append_u16(static_cast<uint16_t>(e.name.size()));
            append_u16(0);
            append_u16(0);
            append_u16(0);
            append_u16(0);
            append_u32(0);
            append_u32(e.local_offset);
            buffer_.insert(buffer_.end(), e.name.begin(), e.name.end());
        }
        const uint32_t cd_size = static_cast<uint32_t>(buffer_.size()) - cd_offset;

        append_u32(0x06054B50U);
        append_u16(0);
        append_u16(0);
        append_u16(static_cast<uint16_t>(central_dir_.size()));
        append_u16(static_cast<uint16_t>(central_dir_.size()));
        append_u32(cd_size);
        append_u32(cd_offset);
        append_u16(0);
        return buffer_;
    }

    bool write_to_file(const std::filesystem::path& path) {
        auto bytes = finalize();
        std::ofstream out(path, std::ios::binary);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return out.good();
    }

private:
    struct CDEntry {
        std::string name;
        uint16_t method;
        uint32_t crc;
        uint32_t comp_size;
        uint32_t uncomp_size;
        uint32_t local_offset;
    };

    void append_u16(uint16_t v) {
        const size_t p = buffer_.size();
        buffer_.resize(p + 2);
        std::memcpy(buffer_.data() + p, &v, 2);
    }

    void append_u32(uint32_t v) {
        const size_t p = buffer_.size();
        buffer_.resize(p + 4);
        std::memcpy(buffer_.data() + p, &v, 4);
    }

    static uint32_t compute_crc32(const std::vector<uint8_t>& data) noexcept {
        uint32_t crc = 0xFFFFFFFFU;
        for (uint8_t b : data) {
            crc ^= b;
            for (int k = 0; k < 8; ++k) {
                crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
            }
        }
        return ~crc;
    }

    std::vector<uint8_t> buffer_;
    std::vector<CDEntry> central_dir_;
};

} // namespace bos::core
