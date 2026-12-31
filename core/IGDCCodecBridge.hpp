#pragma once

#include "DocumentBase.hpp"
#include <filesystem>
#include <optional>
#include <vector>
#include <cstdint>

namespace bos::core {

// How the payload of a .bos container is stored
enum class PayloadCodec : uint16_t {
    RunLength = 0, // Built in; every build can read it
    IGDC      = 1, // BriansDB's IGDC engine; needs a build that includes BriansDB
    Stored    = 2
};

struct alignas(8) BOSContainerHeader {
    char magic[4]{'B', 'O', 'S', '\x01'};
    DocumentType doc_type{DocumentType::Word};
    uint8_t flags{0}; // Bit 0: IGDC payload, bit 1: encrypted document
    PayloadCodec codec{PayloadCodec::RunLength};
    uint64_t raw_byte_size{0};
    uint64_t compressed_byte_size{0};
    uint64_t checksum_fnv1a{0};
};
static_assert(sizeof(BOSContainerHeader) == 32);

class IGDCCodecBridge {
public:
    // Writes to a temporary file first, so a failed save never damages the old one
    static bool save_document(const DocumentBase& doc, const std::filesystem::path& filepath);
    static bool load_document(DocumentBase& doc, const std::filesystem::path& filepath);

    [[nodiscard]] static std::optional<BOSContainerHeader> read_header(const std::filesystem::path& filepath);
    // True when this build was compiled together with BriansDB's IGDC engine
    [[nodiscard]] static bool has_igdc_engine() noexcept;

    [[nodiscard]] static std::vector<uint8_t> compress(std::span<const uint8_t> raw, DocumentType type, PayloadCodec& used);
    [[nodiscard]] static std::vector<uint8_t> decompress(std::span<const uint8_t> packed, size_t expected_size, PayloadCodec codec);
};

} // namespace bos::core
