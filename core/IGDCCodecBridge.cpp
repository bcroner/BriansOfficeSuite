#include "IGDCCodecBridge.hpp"
#include <fstream>
#include <ios>
#include <cstring>

#if defined(BOS_HAS_BRIANSDB)
  #if __has_include("igdc_codec.hpp")
    #include "igdc_codec.hpp"
    #define BOS_IGDC_DIRECT_HEADERS 1
  #endif
  #if __has_include("enwik_transform.hpp")
    #include "enwik_transform.hpp"
  #endif
  #if __has_include("transforms.hpp")
    #include "transforms.hpp"
  #endif
#endif

namespace bos::core {

namespace {

// Fast 64-bit FNV-1a integrity hash for .bos container verification
uint64_t compute_hash64(std::span<const uint8_t> data) noexcept {
    uint64_t hash = 14695981039346656037ULL;
    for (uint8_t b : data) {
        hash ^= static_cast<uint64_t>(b);
        hash *= 1099511628211ULL;
    }
    return hash;
}

// Lightweight lossless RLE + delta fallback when built standalone without BriansDB headers
std::vector<uint8_t> fallback_pack(std::span<const uint8_t> raw) {
    std::vector<uint8_t> out;
    out.reserve(raw.size() + 8);
    size_t i = 0;
    while (i < raw.size()) {
        size_t run = 1;
        while (i + run < raw.size() && raw[i + run] == raw[i] && run < 255) {
            ++run;
        }
        if (run >= 4) {
            out.push_back(0xFF);
            out.push_back(static_cast<uint8_t>(run));
            out.push_back(raw[i]);
            i += run;
        } else {
            if (raw[i] == 0xFF) {
                out.push_back(0xFF);
                out.push_back(1);
                out.push_back(0xFF);
            } else {
                out.push_back(raw[i]);
            }
            ++i;
        }
    }
    return out;
}

std::vector<uint8_t> fallback_unpack(std::span<const uint8_t> comp, size_t expected_size) {
    std::vector<uint8_t> out;
    out.reserve(expected_size);
    size_t i = 0;
    while (i < comp.size()) {
        if (comp[i] == 0xFF && i + 2 < comp.size()) {
            uint8_t count = comp[i + 1];
            uint8_t val = comp[i + 2];
            out.insert(out.end(), count, val);
            i += 3;
        } else {
            out.push_back(comp[i]);
            ++i;
        }
    }
    return out;
}

} // namespace

std::vector<uint8_t> IGDCCodecBridge::compress_igdc(std::span<const uint8_t> raw) {
    if (raw.empty()) return {};
#if defined(BOS_IGDC_DIRECT_HEADERS)
    // Route directly through BriansDB hierarchical dyadic block-swapping IGDC codec
    igdc::IGDCCodec codec;
    std::vector<uint8_t> buf(raw.begin(), raw.end());
    return codec.compress(buf);
#else
    return fallback_pack(raw);
#endif
}

std::vector<uint8_t> IGDCCodecBridge::decompress_igdc(std::span<const uint8_t> compressed, size_t expected_size) {
    if (compressed.empty() || expected_size == 0) return {};
#if defined(BOS_IGDC_DIRECT_HEADERS)
    igdc::IGDCCodec codec;
    std::vector<uint8_t> buf(compressed.begin(), compressed.end());
    return codec.decompress(buf, expected_size);
#else
    return fallback_unpack(compressed, expected_size);
#endif
}

bool IGDCCodecBridge::save_document(const DocumentBase& doc, const std::filesystem::path& filepath) {
    auto raw = doc.serialize_raw();
    auto comp = compress_igdc(raw);

    BOSContainerHeader header{};
    header.doc_type = doc.type();
    header.flags = 0x01; // IGDC active
    header.raw_byte_size = raw.size();
    header.compressed_byte_size = comp.size();
    header.checksum_xxh64 = compute_hash64(raw);

    std::ofstream out(filepath, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!comp.empty()) {
        out.write(reinterpret_cast<const char*>(comp.data()), static_cast<std::streamsize>(comp.size()));
    }
    return out.good();
}

bool IGDCCodecBridge::load_document(DocumentBase& doc, const std::filesystem::path& filepath) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in) return false;

    BOSContainerHeader header{};
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!in || header.magic[0] != 'B' || header.magic[1] != 'O' || header.magic[2] != 'S' || header.magic[3] != '\x01') {
        return false;
    }
    if (header.doc_type != doc.type()) return false;

    std::vector<uint8_t> comp(header.compressed_byte_size);
    if (!comp.empty()) {
        in.read(reinterpret_cast<char*>(comp.data()), static_cast<std::streamsize>(comp.size()));
        if (!in) return false;
    }

    auto raw = decompress_igdc(comp, header.raw_byte_size);
    if (raw.size() != header.raw_byte_size) return false;
    if (compute_hash64(raw) != header.checksum_xxh64) return false;

    return doc.deserialize_raw(raw);
}

} // namespace bos::core
