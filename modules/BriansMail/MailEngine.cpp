#include "MailEngine.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace bos::mail {

namespace {

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return std::string(sv);
}

std::string to_lower(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
    const size_t pos = buf.size();
    buf.resize(pos + 4);
    std::memcpy(buf.data() + pos, &v, 4);
}

void write_str(std::vector<uint8_t>& buf, const std::string& s) {
    write_u32(buf, static_cast<uint32_t>(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
}

bool read_u32(std::span<const uint8_t> data, size_t& offset, uint32_t& out) {
    if (offset + 4 > data.size()) return false;
    std::memcpy(&out, data.data() + offset, 4);
    offset += 4;
    return true;
}

bool read_str(std::span<const uint8_t> data, size_t& offset, std::string& out) {
    uint32_t len = 0;
    if (!read_u32(data, offset, len) || offset + len > data.size()) return false;
    out.assign(reinterpret_cast<const char*>(data.data() + offset), len);
    offset += len;
    return true;
}

} // namespace

MailMessage MIMEParser::parse_raw_rfc5322(std::string_view raw_mime) {
    MailMessage msg;
    size_t header_end = raw_mime.find("\r\n\r\n");
    size_t sep_len = 4;
    if (header_end == std::string_view::npos) {
        header_end = raw_mime.find("\n\n");
        sep_len = 2;
    }

    std::string_view headers = (header_end != std::string_view::npos) ? raw_mime.substr(0, header_end) : raw_mime;
    if (header_end != std::string_view::npos) {
        msg.body_plain = std::string(raw_mime.substr(header_end + sep_len));
    }

    size_t pos = 0;
    while (pos < headers.size()) {
        size_t eol = headers.find('\n', pos);
        std::string_view line = (eol == std::string_view::npos) ? headers.substr(pos) : headers.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

        size_t colon = line.find(':');
        if (colon != std::string_view::npos) {
            std::string key = to_lower(trim(line.substr(0, colon)));
            std::string val = trim(line.substr(colon + 1));
            if (key == "message-id") msg.message_id = std::move(val);
            else if (key == "in-reply-to") msg.in_reply_to = std::move(val);
            else if (key == "from") msg.from = std::move(val);
            else if (key == "to") msg.to = std::move(val);
            else if (key == "subject") msg.subject = std::move(val);
        }
        if (eol == std::string_view::npos) break;
        pos = eol + 1;
    }

    if (msg.message_id.empty()) {
        msg.message_id = "<msg-" + std::to_string(std::hash<std::string_view>{}(raw_mime)) + "@bos.local>";
    }
    return msg;
}

MailStoreDocument::MailStoreDocument() : DocumentBase(bos::core::DocumentType::Mail) {}

void MailStoreDocument::ingest_raw_mime(std::string_view raw_mime) {
    add_message(MIMEParser::parse_raw_rfc5322(raw_mime));
}

void MailStoreDocument::add_message(MailMessage msg) {
    if (!msg.in_reply_to.empty()) {
        auto it = msg_id_to_thread_.find(msg.in_reply_to);
        if (it != msg_id_to_thread_.end()) {
            msg.thread_id = it->second;
        }
    }
    if (msg.thread_id.empty()) {
        msg.thread_id = msg.message_id;
    }

    const size_t idx = messages_.size();
    msg_id_to_thread_[msg.message_id] = msg.thread_id;
    thread_index_[msg.thread_id].push_back(idx);
    messages_.push_back(std::move(msg));
}

std::vector<const MailMessage*> MailStoreDocument::get_thread(const std::string& thread_id) const {
    std::vector<const MailMessage*> out;
    auto it = thread_index_.find(thread_id);
    if (it != thread_index_.end()) {
        out.reserve(it->second.size());
        for (size_t idx : it->second) out.push_back(&messages_[idx]);
    }
    return out;
}

std::vector<const MailMessage*> MailStoreDocument::search(std::string_view keyword) const {
    std::vector<const MailMessage*> hits;
    const std::string needle = to_lower(keyword);
    for (const auto& m : messages_) {
        if (to_lower(m.subject).find(needle) != std::string::npos ||
            to_lower(m.body_plain).find(needle) != std::string::npos ||
            to_lower(m.from).find(needle) != std::string::npos) {
            hits.push_back(&m);
        }
    }
    return hits;
}

void MailStoreDocument::xor_stream_cipher(std::vector<uint8_t>& data) const {
    if (encryption_key_.empty()) return;
    uint64_t state = 0x9E3779B97F4A7C15ULL;
    for (char c : encryption_key_) {
        state ^= static_cast<uint8_t>(c);
        state *= 0xBF58476D1CE4E5B9ULL;
    }
    for (size_t i = 0; i < data.size(); ++i) {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        uint8_t keystream_byte = static_cast<uint8_t>((state * 0x2545F4914F6CDD1DULL) >> 56);
        data[i] ^= keystream_byte;
    }
}

void MailStoreDocument::rebuild_indexes() {
    msg_id_to_thread_.clear();
    thread_index_.clear();
    for (size_t i = 0; i < messages_.size(); ++i) {
        msg_id_to_thread_[messages_[i].message_id] = messages_[i].thread_id;
        thread_index_[messages_[i].thread_id].push_back(i);
    }
}

std::vector<uint8_t> MailStoreDocument::serialize_raw() const {
    std::vector<uint8_t> payload;
    write_u32(payload, static_cast<uint32_t>(messages_.size()));
    for (const auto& m : messages_) {
        write_str(payload, m.message_id);
        write_str(payload, m.in_reply_to);
        write_str(payload, m.thread_id);
        write_str(payload, m.from);
        write_str(payload, m.to);
        write_str(payload, m.subject);
        write_str(payload, m.body_plain);
    }

    xor_stream_cipher(payload);

    std::vector<uint8_t> out(9, 0);
    std::memcpy(out.data(), "BOS_MAL1", 8);
    out[8] = encryption_key_.empty() ? 0x00 : 0x01;
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

bool MailStoreDocument::deserialize_raw(std::span<const uint8_t> raw_in) {
    if (raw_in.size() < 13 || std::memcmp(raw_in.data(), "BOS_MAL1", 8) != 0) return false;
    const bool is_encrypted = (raw_in[8] == 0x01);
    if (is_encrypted && encryption_key_.empty()) return false;

    std::vector<uint8_t> payload(raw_in.begin() + 9, raw_in.end());
    if (is_encrypted) xor_stream_cipher(payload);

    size_t offset = 0;
    uint32_t count = 0;
    if (!read_u32(payload, offset, count)) return false;

    std::vector<MailMessage> restored;
    restored.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        MailMessage m;
        if (!read_str(payload, offset, m.message_id)) return false;
        if (!read_str(payload, offset, m.in_reply_to)) return false;
        if (!read_str(payload, offset, m.thread_id)) return false;
        if (!read_str(payload, offset, m.from)) return false;
        if (!read_str(payload, offset, m.to)) return false;
        if (!read_str(payload, offset, m.subject)) return false;
        if (!read_str(payload, offset, m.body_plain)) return false;
        restored.push_back(std::move(m));
    }

    messages_ = std::move(restored);
    rebuild_indexes();
    return true;
}

} // namespace bos::mail
