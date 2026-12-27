#pragma once
#include "DocumentBase.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bos::mail {

struct MailAttachment {
    std::string filename;
    std::string mime_type{"application/octet-stream"};
    std::vector<uint8_t> data;
};

struct MailMessage {
    std::string message_id;
    std::string in_reply_to;
    std::string thread_id;
    std::string from;
    std::string to;
    std::string subject;
    uint64_t timestamp_unix_ms{0};
    std::string body_plain;
    std::vector<MailAttachment> attachments;
    bool is_read{false};
};

class MIMEParser {
public:
    // Parses raw RFC 5322 / MIME email text into a structured MailMessage
    [[nodiscard]] static MailMessage parse_raw_rfc5322(std::string_view raw_mime);
};

class MailStoreDocument final : public bos::core::DocumentBase {
public:
    MailStoreDocument();

    // Ingests raw MIME message, resolves thread_id, and indexes for O(1) lookup
    void ingest_raw_mime(std::string_view raw_mime);
    void add_message(MailMessage msg);

    [[nodiscard]] std::vector<const MailMessage*> get_thread(const std::string& thread_id) const;
    [[nodiscard]] std::vector<const MailMessage*> search(std::string_view keyword) const;
    [[nodiscard]] size_t message_count() const noexcept { return messages_.size(); }

    // Optional symmetric stream cipher key (sets Bit 1 in BOSContainerHeader::flags)
    void set_encryption_key(std::string key) { encryption_key_ = std::move(key); }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override;
    bool deserialize_raw(std::span<const uint8_t> payload) override;

private:
    void rebuild_indexes();
    void xor_stream_cipher(std::vector<uint8_t>& data) const;

    std::vector<MailMessage> messages_;
    std::unordered_map<std::string, std::string> msg_id_to_thread_;
    std::unordered_map<std::string, std::vector<size_t>> thread_index_;
    std::string encryption_key_;
};

} // namespace bos::mail
