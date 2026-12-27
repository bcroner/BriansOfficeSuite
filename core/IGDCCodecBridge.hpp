#pragma once

#include "DocumentBase.hpp"
#include <filesystem>
#include <vector>
#include <cstdint>

namespace bos::core {

struct alignas(8) BOSContainerHeader {
    char magic[4]{'B', 'O', 'S', '\x01'};
    DocumentType doc_type{DocumentType::Word};
    uint8_t flags{0x01};
    uint16_t reserved{0};
    uint64_t raw_byte_size{0};
    uint64_t compressed_byte_size{0};
    uint64_t checksum_xxh64{0};
};

class IGDCCodecBridge {
public:
    static bool save_document(const DocumentBase& doc, const std::filesystem::path& filepath);
    static bool load_document(DocumentBase& doc, const std::filesystem::path& filepath);

    [[nodiscard]] static std::vector<uint8_t> compress_igdc(std::span<const uint8_t> raw);
    [[nodiscard]] static std::vector<uint8_t> decompress_igdc(std::span<const uint8_t> compressed, size_t expected_size);
};

} // namespace bos::core
