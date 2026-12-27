#include "IGDCCodecBridge.hpp"
#include <fstream>
#include <ios>

namespace bos::core {

std::vector<uint8_t> IGDCCodecBridge::compress_igdc(std::span<const uint8_t> raw) {
    return std::vector<uint8_t>(raw.begin(), raw.end());
}

std::vector<uint8_t> IGDCCodecBridge::decompress_igdc(std::span<const uint8_t> compressed, size_t /*expected_size*/) {
    return std::vector<uint8_t>(compressed.begin(), compressed.end());
}

bool IGDCCodecBridge::save_document(const DocumentBase& doc, const std::filesystem::path& filepath) {
    auto raw = doc.serialize_raw();
    auto comp = compress_igdc(raw);
    BOSContainerHeader header{};
    header.doc_type = doc.type();
    header.raw_byte_size = raw.size();
    header.compressed_byte_size = comp.size();

    std::ofstream out(filepath, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(comp.data()), static_cast<std::streamsize>(comp.size()));
    return out.good();
}

bool IGDCCodecBridge::load_document(DocumentBase& doc, const std::filesystem::path& filepath) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in) return false;
    BOSContainerHeader header{};
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (header.magic[0] != 'B' || header.magic[1] != 'O' || header.magic[2] != 'S') return false;

    std::vector<uint8_t> comp(header.compressed_byte_size);
    in.read(reinterpret_cast<char*>(comp.data()), static_cast<std::streamsize>(comp.size()));
    auto raw = decompress_igdc(comp, header.raw_byte_size);
    return doc.deserialize_raw(raw);
}

} // namespace bos::core
