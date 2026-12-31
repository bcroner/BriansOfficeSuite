#include "IGDCCodecBridge.hpp"
#include "ByteStream.hpp"
#include <cstring>
#include <exception>
#include <fstream>

#if defined(BOS_HAS_IGDC)
  #include "igdc.hpp"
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

// Built-in run-length coding, used when BriansDB is not part of the build
std::vector<uint8_t> run_length_pack(std::span<const uint8_t> raw) {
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

std::vector<uint8_t> run_length_unpack(std::span<const uint8_t> comp, size_t expected_size) {
    std::vector<uint8_t> out;
    out.reserve(expected_size);
    size_t i = 0;
    while (i < comp.size()) {
        if (comp[i] == 0xFF && i + 2 < comp.size()) {
            uint8_t count = comp[i + 1];
            uint8_t val = comp[i + 2];
            if (out.size() + count > expected_size) return {};
            out.insert(out.end(), count, val);
            i += 3;
        } else {
            if (out.size() == expected_size) return {};
            out.push_back(comp[i]);
            ++i;
        }
    }
    return out;
}

constexpr std::string_view kMetadataMagic = "BOSMETA1";

void append_metadata(std::vector<uint8_t>& file, const DocumentMetadata& m) {
    ByteWriter w;
    w.bytes(kMetadataMagic);
    w.str(m.title);
    w.str(m.author);
    w.u64(m.created_unix_ms);
    w.u64(m.modified_unix_ms);
    const auto bytes = w.take();
    file.insert(file.end(), bytes.begin(), bytes.end());
}

} // namespace

bool IGDCCodecBridge::has_igdc_engine() noexcept {
#if defined(BOS_HAS_IGDC)
    return true;
#else
    return false;
#endif
}

std::vector<uint8_t> IGDCCodecBridge::compress(std::span<const uint8_t> raw, DocumentType type, PayloadCodec& used) {
    std::vector<uint8_t> best = run_length_pack(raw);
    used = PayloadCodec::RunLength;
    if (best.size() >= raw.size()) {
        best.assign(raw.begin(), raw.end());
        used = PayloadCodec::Stored;
    }
#if defined(BOS_HAS_IGDC)
    const bool text = type == DocumentType::Word || type == DocumentType::Mail;
    try {
        auto packed = igdc::compress(raw, text ? igdc::StreamType::Text : igdc::StreamType::Database);
        if (packed.size() < best.size()) {
            best = std::move(packed);
            used = PayloadCodec::IGDC;
        }
    } catch (const std::exception&) {
        // Keep the built-in coding
    }
#else
    (void)type;
#endif
    return best;
}

std::vector<uint8_t> IGDCCodecBridge::decompress(std::span<const uint8_t> packed, size_t expected_size, PayloadCodec codec) {
    if (codec == PayloadCodec::RunLength) {
        // Three packed bytes expand to at most 255, which bounds a corrupt size field
        if (expected_size / 85 > packed.size()) return {};
        return run_length_unpack(packed, expected_size);
    }
    if (codec == PayloadCodec::Stored) return {packed.begin(), packed.end()};
#if defined(BOS_HAS_IGDC)
    if (codec == PayloadCodec::IGDC) {
        try {
            return igdc::decompress(packed);
        } catch (const std::exception&) {
            return {};
        }
    }
#endif
    return {};
}

bool IGDCCodecBridge::save_document(const DocumentBase& doc, const std::filesystem::path& filepath) {
    const auto raw = doc.serialize_raw();
    if (raw.empty()) return false;

    BOSContainerHeader header{};
    const auto payload = compress(raw, doc.type(), header.codec);
    header.doc_type = doc.type();
    header.flags = static_cast<uint8_t>((header.codec == PayloadCodec::IGDC ? 1 : 0) | (doc.is_encrypted() ? 2 : 0));
    header.raw_byte_size = raw.size();
    header.compressed_byte_size = payload.size();
    header.checksum_fnv1a = compute_hash64(raw);

    std::vector<uint8_t> file(sizeof(header));
    std::memcpy(file.data(), &header, sizeof(header));
    file.insert(file.end(), payload.begin(), payload.end());
    // Older versions stop reading at the payload. Titles of encrypted documents stay out.
    if (!doc.is_encrypted()) append_metadata(file, doc.metadata());

    std::error_code ec;
    auto temp = filepath;
    temp += ".part";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        out.close();
        if (out.fail()) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, filepath, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return false;
    }
    return true;
}

std::optional<BOSContainerHeader> IGDCCodecBridge::read_header(const std::filesystem::path& filepath) {
    std::ifstream in(filepath, std::ios::binary);
    BOSContainerHeader header{};
    if (!in.read(reinterpret_cast<char*>(&header), sizeof(header))) return std::nullopt;
    if (std::memcmp(header.magic, "BOS\x01", 4) != 0) return std::nullopt;
    return header;
}

bool IGDCCodecBridge::load_document(DocumentBase& doc, const std::filesystem::path& filepath) {
    const auto header = read_header(filepath);
    if (!header || header->doc_type != doc.type()) return false;

    std::ifstream in(filepath, std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (file.size() < sizeof(BOSContainerHeader) || header->compressed_byte_size > file.size() - sizeof(BOSContainerHeader)) return false;

    const auto body = std::span(file).subspan(sizeof(BOSContainerHeader));
    const auto raw = decompress(body.first(static_cast<size_t>(header->compressed_byte_size)), static_cast<size_t>(header->raw_byte_size), header->codec);
    if (raw.size() != header->raw_byte_size || compute_hash64(raw) != header->checksum_fnv1a) return false;
    if (!doc.deserialize_raw(raw)) return false;

    ByteReader meta(body.subspan(static_cast<size_t>(header->compressed_byte_size)));
    DocumentMetadata m;
    if (meta.magic(kMetadataMagic) && meta.str(m.title) && meta.str(m.author) && meta.u64(m.created_unix_ms) && meta.u64(m.modified_unix_ms)) {
        doc.metadata() = m;
    }
    return true;
}

} // namespace bos::core
