#include "MailEngine.hpp"
#include "CryptoBox.hpp"
#include "MailPreviewRenderer.hpp"
#include "MimeCodec.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <functional>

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

struct Headers {
    std::vector<std::pair<std::string, std::string>> items; // Lower-case name, unfolded value

    [[nodiscard]] std::string get(std::string_view name) const {
        for (const auto& [k, v] : items) if (k == name) return v;
        return {};
    }
};

// Splits "headers, blank line, body"
std::pair<Headers, std::string_view> split_message(std::string_view raw) {
    Headers h;
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t eol = raw.find('\n', pos);
        std::string_view line = raw.substr(pos, eol == std::string_view::npos ? std::string_view::npos : eol - pos);
        pos = eol == std::string_view::npos ? raw.size() : eol + 1;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) return {std::move(h), raw.substr(pos)};
        if ((line.front() == ' ' || line.front() == '\t') && !h.items.empty()) {
            h.items.back().second += " " + trim(line);
            continue;
        }
        const size_t colon = line.find(':');
        if (colon != std::string_view::npos) h.items.emplace_back(to_lower(trim(line.substr(0, colon))), trim(line.substr(colon + 1)));
    }
    return {std::move(h), {}};
}

// "text/plain; charset=utf-8; name=\"a b\"" -> value and one parameter
std::string header_value(std::string_view s) { return to_lower(trim(s.substr(0, s.find(';')))); }

std::string header_param(std::string_view s, std::string_view name) {
    size_t i = s.find(';');
    while (i != std::string_view::npos && i < s.size()) {
        const size_t start = i + 1;
        bool quoted = false;
        for (i = start; i < s.size() && (quoted || s[i] != ';'); ++i) if (s[i] == '"') quoted = !quoted;
        const std::string_view part = s.substr(start, i - start);
        const size_t eq = part.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string key = to_lower(trim(part.substr(0, eq)));
        std::string val = trim(part.substr(eq + 1));
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') val = val.substr(1, val.size() - 2);
        if (key == name) return mime::decode_header(val);
        if (key == std::string(name) + "*") { // RFC 2231: charset'language'percent-encoded
            const size_t q = val.find('\'', val.find('\'') + 1);
            std::string enc = q == std::string::npos ? val : val.substr(q + 1);
            for (char& c : enc) if (c == '%') c = '=';
            return mime::to_utf8(mime::quoted_printable_decode(enc), val.substr(0, val.find('\'')));
        }
    }
    return {};
}

std::string without_cr(std::string s) {
    std::erase(s, '\r');
    return s;
}

std::string html_to_text(const std::string& html) {
    std::string out;
    for (const auto& line : MailPreviewRenderer::render_body(html)) out += line.text + "\n";
    return out;
}

void parse_part(const Headers& h, std::string_view body, MailMessage& msg, int depth) {
    const std::string type_line = h.get("content-type");
    const std::string type = type_line.empty() ? "text/plain" : header_value(type_line);
    if (type.starts_with("multipart/") && depth < 16) {
        const std::string boundary = "--" + header_param(type_line, "boundary");
        if (boundary.size() > 2) {
            size_t part_start = std::string_view::npos;
            for (size_t pos = 0; pos < body.size();) {
                const size_t eol = body.find('\n', pos);
                const size_t next = eol == std::string_view::npos ? body.size() : eol + 1;
                const std::string_view line = body.substr(pos, next - pos);
                const std::string rest = line.starts_with(boundary) ? trim(line.substr(boundary.size())) : "x";
                if (rest.empty() || rest == "--") {
                    if (part_start != std::string_view::npos) {
                        std::string_view part = body.substr(part_start, pos - part_start);
                        if (part.ends_with('\n')) part.remove_suffix(1); // The break before a boundary belongs to it
                        if (part.ends_with('\r')) part.remove_suffix(1);
                        const auto [ph, pb] = split_message(part);
                        parse_part(ph, pb, msg, depth + 1);
                    }
                    part_start = next;
                    if (rest == "--") return;
                }
                pos = next;
            }
            if (part_start != std::string_view::npos && part_start < body.size()) { // Missing final boundary
                const auto [ph, pb] = split_message(body.substr(part_start));
                parse_part(ph, pb, msg, depth + 1);
            }
            return;
        }
    }

    const std::string encoding = to_lower(trim(h.get("content-transfer-encoding")));
    std::string data = encoding == "base64" ? mime::base64_decode(body)
                     : encoding == "quoted-printable" ? mime::quoted_printable_decode(body)
                     : std::string(body);
    const std::string disposition = h.get("content-disposition");
    std::string filename = header_param(disposition, "filename");
    if (filename.empty()) filename = header_param(type_line, "name");
    const bool attached = header_value(disposition) == "attachment" || !filename.empty() || !type.starts_with("text/");
    if (attached) {
        if (filename.empty()) filename = "attachment-" + std::to_string(msg.attachments.size() + 1);
        msg.attachments.push_back({std::move(filename), type, {data.begin(), data.end()}});
        return;
    }
    std::string text = without_cr(mime::to_utf8(std::move(data), header_param(type_line, "charset")));
    if (type == "text/html") msg.body_html += text;
    else msg.body_plain += (msg.body_plain.empty() ? "" : "\n") + text;
}

// Any control character in a header could start a new one
std::string header_safe(std::string_view s) {
    std::string out(s);
    for (char& c : out) if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) c = ' ';
    return out;
}

// Address lists keep their addresses readable: only display names are encoded
std::string encode_addresses(std::string_view list) {
    std::string out, entry;
    bool quoted = false;
    const auto flush = [&] {
        const std::string e = trim(entry);
        entry.clear();
        if (e.empty()) return;
        if (!out.empty()) out += ",\r\n ";
        const size_t lt = e.rfind('<');
        std::string name = lt == std::string::npos ? "" : trim(std::string_view(e).substr(0, lt));
        const bool ascii = std::all_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
        if (!ascii) std::erase(name, '"');
        out += lt == std::string::npos ? header_safe(e) : (ascii ? header_safe(name) : mime::encode_header(name)) + " " + header_safe(e.substr(lt));
    };
    for (char c : list) {
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == ',' || c == ';')) flush();
        else entry.push_back(c);
    }
    flush();
    return out;
}

std::string text_part(const std::string& type, std::string_view text) {
    return "Content-Type: " + type + "; charset=UTF-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n" + mime::quoted_printable_encode(text) + "\r\n";
}

std::string body_part(const MailMessage& m, const std::string& boundary) {
    if (m.body_html.empty()) return text_part("text/plain", m.body_plain);
    std::string out = "Content-Type: multipart/alternative; boundary=\"" + boundary + "\"\r\n\r\n";
    out += "--" + boundary + "\r\n" + text_part("text/plain", m.body_plain);
    out += "--" + boundary + "\r\n" + text_part("text/html", m.body_html);
    return out + "--" + boundary + "--\r\n";
}

} // namespace

MailMessage MIMEParser::parse_raw_rfc5322(std::string_view raw_mime) {
    MailMessage msg;
    const auto [h, body] = split_message(raw_mime);
    msg.message_id = h.get("message-id");
    msg.in_reply_to = h.get("in-reply-to");
    if (msg.in_reply_to.empty()) { // The last reference is the message replied to
        const std::string refs = h.get("references");
        if (const size_t lt = refs.rfind('<'); lt != std::string::npos) msg.in_reply_to = trim(std::string_view(refs).substr(lt));
    }
    msg.from = mime::decode_header(h.get("from"));
    msg.to = mime::decode_header(h.get("to"));
    msg.cc = mime::decode_header(h.get("cc"));
    msg.bcc = mime::decode_header(h.get("bcc"));
    msg.subject = mime::decode_header(h.get("subject"));
    msg.timestamp_unix_ms = mime::parse_date_ms(h.get("date")).value_or(0);
    parse_part(h, body, msg, 0);
    if (msg.body_plain.empty() && !msg.body_html.empty()) msg.body_plain = html_to_text(msg.body_html);
    if (msg.message_id.empty()) {
        msg.message_id = "<msg-" + std::to_string(std::hash<std::string_view>{}(raw_mime)) + "@bos.local>";
    }
    return msg;
}

std::string MIMEParser::build_rfc5322(const MailMessage& m, bool include_bcc) {
    const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    const std::string seed = std::to_string(std::hash<std::string>{}(m.message_id + m.subject + m.body_plain)) + "." + std::to_string(now);
    std::string out = "Date: " + mime::format_date(m.timestamp_unix_ms != 0 ? m.timestamp_unix_ms : now) + "\r\n";
    out += "Message-ID: " + (m.message_id.empty() ? "<" + seed + "@bos.local>" : header_safe(m.message_id)) + "\r\n";
    if (!m.in_reply_to.empty()) out += "In-Reply-To: " + header_safe(m.in_reply_to) + "\r\nReferences: " + header_safe(m.in_reply_to) + "\r\n";
    out += "From: " + encode_addresses(m.from) + "\r\n";
    out += "To: " + encode_addresses(m.to) + "\r\n";
    if (!m.cc.empty()) out += "Cc: " + encode_addresses(m.cc) + "\r\n";
    if (include_bcc && !m.bcc.empty()) out += "Bcc: " + encode_addresses(m.bcc) + "\r\n";
    out += "Subject: " + mime::encode_header(m.subject) + "\r\nMIME-Version: 1.0\r\n";
    if (m.attachments.empty()) return out + body_part(m, "=_bos_alt_" + seed);

    const std::string mixed = "=_bos_mixed_" + seed;
    out += "Content-Type: multipart/mixed; boundary=\"" + mixed + "\"\r\n\r\n--" + mixed + "\r\n" + body_part(m, "=_bos_alt_" + seed);
    for (const auto& a : m.attachments) {
        std::string name = header_safe(a.filename);
        std::erase(name, '"');
        const std::string type = a.mime_type.empty() ? "application/octet-stream" : header_safe(a.mime_type);
        out += "--" + mixed + "\r\nContent-Type: " + type + "\r\nContent-Transfer-Encoding: base64\r\n";
        out += "Content-Disposition: attachment; filename=\"" + mime::encode_header(name) + "\"\r\n\r\n";
        out += mime::base64_encode(a.data, 76) + "\r\n";
    }
    return out + "--" + mixed + "--\r\n";
}

MailStoreDocument::MailStoreDocument() : DocumentBase(bos::core::DocumentType::Mail) {}

void MailStoreDocument::ingest_raw_mime(std::string_view raw_mime) {
    add_message(MIMEParser::parse_raw_rfc5322(raw_mime));
}

void MailStoreDocument::add_message(MailMessage msg) {
    if (msg.body_plain.empty() && !msg.body_html.empty()) { // Search, replies and exports work on the plain text
        for (const auto& line : MailPreviewRenderer::render_body(msg.body_html)) msg.body_plain += line.text + "\n";
    }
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

void MailStoreDocument::rebuild_indexes() {
    msg_id_to_thread_.clear();
    thread_index_.clear();
    for (size_t i = 0; i < messages_.size(); ++i) {
        msg_id_to_thread_[messages_[i].message_id] = messages_[i].thread_id;
        thread_index_[messages_[i].thread_id].push_back(i);
    }
}

namespace {

// Versions before 4.0 obscured "encrypted" stores with an xorshift stream. That is not
// encryption; it is only kept so that those files can still be opened.
void legacy_xor(std::vector<uint8_t>& data, const std::string& key) {
    uint64_t state = 0x9E3779B97F4A7C15ULL;
    for (char c : key) {
        state ^= static_cast<uint8_t>(c);
        state *= 0xBF58476D1CE4E5B9ULL;
    }
    for (auto& byte : data) {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        byte ^= static_cast<uint8_t>((state * 0x2545F4914F6CDD1DULL) >> 56);
    }
}

bool read_text_fields(bos::core::ByteReader& in, MailMessage& m) {
    return in.str(m.message_id) && in.str(m.in_reply_to) && in.str(m.thread_id) && in.str(m.from) && in.str(m.to) && in.str(m.subject) && in.str(m.body_plain);
}

} // namespace

std::vector<uint8_t> MailStoreDocument::serialize_raw() const {
    bos::core::ByteWriter w;
    w.u32(static_cast<uint32_t>(messages_.size()));
    for (const auto& m : messages_) {
        for (const auto* s : {&m.message_id, &m.in_reply_to, &m.thread_id, &m.from, &m.to, &m.subject, &m.body_plain, &m.cc, &m.bcc, &m.body_html}) w.str(*s);
        w.u64(m.timestamp_unix_ms);
        w.u8(m.is_read ? 1 : 0);
        w.u32(static_cast<uint32_t>(m.attachments.size()));
        for (const auto& a : m.attachments) { w.str(a.filename); w.str(a.mime_type); w.blob(a.data); }
        w.props(m.props);
    }
    w.props(props_);
    const auto payload = w.take();

    bos::core::ByteWriter out;
    out.bytes("BOS_MAL2");
    if (encryption_key_.empty()) {
        out.u8(0);
        out.bytes(payload);
        return out.take();
    }
    const auto sealed = bos::core::CryptoBox::seal(encryption_key_, payload);
    if (!sealed) return {};
    out.u8(1);
    out.bytes(*sealed);
    return out.take();
}

bool MailStoreDocument::deserialize_raw(std::span<const uint8_t> raw) {
    bos::core::ByteReader head(raw);
    const bool v1 = head.magic("BOS_MAL1");
    uint8_t encrypted = 0;
    if ((!v1 && !head.magic("BOS_MAL2")) || !head.u8(encrypted)) return false;
    if (encrypted != 0 && encryption_key_.empty()) return false;

    std::vector<uint8_t> payload(raw.begin() + 9, raw.end());
    if (encrypted != 0 && v1) legacy_xor(payload, encryption_key_);
    else if (encrypted != 0) {
        auto opened = bos::core::CryptoBox::open(encryption_key_, payload);
        if (!opened) return false;
        payload = std::move(*opened);
    }

    bos::core::ByteReader in(payload);
    uint32_t count = 0;
    if (!in.u32(count)) return false;
    std::vector<MailMessage> restored;
    for (uint32_t i = 0; i < count; ++i) {
        MailMessage m;
        if (!read_text_fields(in, m)) return false;
        if (!v1) {
            uint8_t read = 0;
            uint32_t files = 0;
            if (!in.str(m.cc) || !in.str(m.bcc) || !in.str(m.body_html) || !in.u64(m.timestamp_unix_ms) || !in.u8(read) || !in.u32(files)) return false;
            m.is_read = read != 0;
            for (uint32_t f = 0; f < files; ++f) {
                MailAttachment a;
                if (!in.str(a.filename) || !in.str(a.mime_type) || !in.blob(a.data)) return false;
                m.attachments.push_back(std::move(a));
            }
            if (!in.props(m.props)) return false;
        }
        restored.push_back(std::move(m));
    }
    bos::core::PropertyMap props;
    if (!v1 && !in.props(props)) return false;

    messages_ = std::move(restored);
    props_ = std::move(props);
    rebuild_indexes();
    return true;
}

} // namespace bos::mail
