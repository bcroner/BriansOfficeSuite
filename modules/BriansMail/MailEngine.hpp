#pragma once
#include "ByteStream.hpp"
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
    std::string body_plain; // For an HTML-only message: its text
    std::vector<MailAttachment> attachments;
    bool is_read{false};
    std::string cc{};
    std::string bcc{};
    std::string body_html{};
    bos::core::PropertyMap props{}; // Star, archive, priority, ... as saved by the app
};

class MIMEParser {
public:
    // Parses raw RFC 5322 / MIME email text into a structured MailMessage
    [[nodiscard]] static MailMessage parse_raw_rfc5322(std::string_view raw_mime);
    // Complete message text with CRLF line ends. Bcc is only written when asked for
    // (a local export), never for a message that goes out.
    [[nodiscard]] static std::string build_rfc5322(const MailMessage& msg, bool include_bcc = false);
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
    [[nodiscard]] const std::vector<MailMessage>& messages() const noexcept { return messages_; }
    [[nodiscard]] std::vector<MailMessage>& messages() noexcept { return messages_; }
    [[nodiscard]] bool contains(const std::string& message_id) const { return msg_id_to_thread_.contains(message_id); }
    bos::core::PropertyMap& properties() noexcept { return props_; }
    [[nodiscard]] const bos::core::PropertyMap& properties() const noexcept { return props_; }

    // With a key set, saved stores are encrypted (ChaCha20-Poly1305, see CryptoBox).
    // If this build has no OpenSSL, saving fails instead of writing plain text.
    void set_encryption_key(std::string key) { encryption_key_ = std::move(key); }
    [[nodiscard]] bool is_encrypted() const noexcept override { return !encryption_key_.empty(); }

    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override;
    bool deserialize_raw(std::span<const uint8_t> payload) override;

private:
    void rebuild_indexes();

    std::vector<MailMessage> messages_;
    std::unordered_map<std::string, std::string> msg_id_to_thread_;
    std::unordered_map<std::string, std::vector<size_t>> thread_index_;
    std::string encryption_key_;
    bos::core::PropertyMap props_;
};

} // namespace bos::mail
