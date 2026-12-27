#pragma once
#include "../../core/DocumentBase.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bos::mail {

struct PackedMailAttachment {
    uint64_t message_id{0};
    std::string filename;
    std::string mime_type{"application/octet-stream"};
    std::vector<uint8_t> bytes;
};

class MailAttachmentVault : public bos::core::DocumentBase {
public:
    MailAttachmentVault() : bos::core::DocumentBase(bos::core::DocumentType::Mail) {
        metadata().title = "BriansMail Attachment Vault";
    }

    bool attach_file(uint64_t message_id,
                     const std::filesystem::path& filepath,
                     std::string mime_type = "") {
        std::ifstream in(filepath, std::ios::binary);
        if (!in) return false;

        std::vector<uint8_t> payload(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());

        if (mime_type.empty()) {
            mime_type = infer_mime_type(filepath.extension().string());
        }
        attachments_[message_id].push_back(
            PackedMailAttachment{message_id, filepath.filename().string(), std::move(mime_type), std::move(payload)});
        return true;
    }

    void attach_bytes(uint64_t message_id,
                      std::string filename,
                      std::vector<uint8_t> bytes,
                      std::string mime_type = "application/octet-stream") {
        attachments_[message_id].push_back(
            PackedMailAttachment{message_id, std::move(filename), std::move(mime_type), std::move(bytes)});
    }

    [[nodiscard]] const std::vector<PackedMailAttachment>& get_attachments(uint64_t message_id) const noexcept {
        static const std::vector<PackedMailAttachment> kEmpty;
        auto it = attachments_.find(message_id);
        return (it != attachments_.end()) ? it->second : kEmpty;
    }

    [[nodiscard]] size_t total_attachment_count() const noexcept {
        size_t total = 0;
        for (const auto& [id, list] : attachments_) total += list.size();
        return total;
    }

    bool extract_to_file(uint64_t message_id,
                         size_t attachment_idx,
                         const std::filesystem::path& output_path) const {
        const auto& list = get_attachments(message_id);
        if (attachment_idx >= list.size()) return false;
        std::ofstream out(output_path, std::ios::binary);
        if (!out) return false;
        const auto& bytes = list[attachment_idx].bytes;
        if (!bytes.empty()) {
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        return out.good();
    }

    void clear() noexcept { attachments_.clear(); }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override {
        std::vector<uint8_t> out;
        out.insert(out.end(), {'B', 'O', 'S', '_', 'M', 'A', 'T', 'T'});
        write_u32(out, static_cast<uint32_t>(total_attachment_count()));

        for (const auto& [msg_id, list] : attachments_) {
            for (const auto& att : list) {
                write_u64(out, msg_id);
                write_str(out, att.filename);
                write_str(out, att.mime_type);
                write_u32(out, static_cast<uint32_t>(att.bytes.size()));
                out.insert(out.end(), att.bytes.begin(), att.bytes.end());
            }
        }
        return out;
    }

    bool deserialize_raw(std::span<const uint8_t> data) override {
        if (data.size() < 12 || std::memcmp(data.data(), "BOS_MATT", 8) != 0) return false;
        size_t off = 8;

        uint32_t count = 0;
        if (!read_u32(data, off, count) || count > 100000) return false;

        std::unordered_map<uint64_t, std::vector<PackedMailAttachment>> loaded;
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t msg_id = 0;
            std::string fname;
            std::string mime;
            uint32_t byte_len = 0;
            if (!read_u64(data, off, msg_id) ||
                !read_str(data, off, fname) ||
                !read_str(data, off, mime) ||
                !read_u32(data, off, byte_len) ||
                off + byte_len > data.size()) {
                return false;
            }
            std::vector<uint8_t> payload(data.begin() + static_cast<ptrdiff_t>(off),
                                         data.begin() + static_cast<ptrdiff_t>(off + byte_len));
            off += byte_len;
            loaded[msg_id].push_back(PackedMailAttachment{msg_id, std::move(fname), std::move(mime), std::move(payload)});
        }
        attachments_ = std::move(loaded);
        return true;
    }

private:
    [[nodiscard]] static std::string infer_mime_type(std::string_view ext) {
        if (ext == ".pdf" || ext == ".PDF") return "application/pdf";
        if (ext == ".csv" || ext == ".CSV") return "text/csv";
        if (ext == ".bos" || ext == ".BOS") return "application/x-brians-office";
        if (ext == ".txt" || ext == ".md") return "text/plain";
        if (ext == ".png" || ext == ".PNG") return "image/png";
        return "application/octet-stream";
    }

    static void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
        const size_t pos = buf.size();
        buf.resize(pos + 4);
        std::memcpy(buf.data() + pos, &v, 4);
    }

    static void write_u64(std::vector<uint8_t>& buf, uint64_t v) {
        const size_t pos = buf.size();
        buf.resize(pos + 8);
        std::memcpy(buf.data() + pos, &v, 8);
    }

    static void write_str(std::vector<uint8_t>& buf, std::string_view sv) {
        write_u32(buf, static_cast<uint32_t>(sv.size()));
        buf.insert(buf.end(), sv.begin(), sv.end());
    }

    static bool read_u32(std::span<const uint8_t> buf, size_t& off, uint32_t& out) {
        if (off + 4 > buf.size()) return false;
        std::memcpy(&out, buf.data() + off, 4);
        off += 4;
        return true;
    }

    static bool read_u64(std::span<const uint8_t> buf, size_t& off, uint64_t& out) {
        if (off + 8 > buf.size()) return false;
        std::memcpy(&out, buf.data() + off, 8);
        off += 8;
        return true;
    }

    static bool read_str(std::span<const uint8_t> buf, size_t& off, std::string& out) {
        uint32_t len = 0;
        if (!read_u32(buf, off, len) || off + len > buf.size()) return false;
        out.assign(reinterpret_cast<const char*>(buf.data() + off), len);
        off += len;
        return true;
    }

    std::unordered_map<uint64_t, std::vector<PackedMailAttachment>> attachments_;
};

} // namespace bos::mail
