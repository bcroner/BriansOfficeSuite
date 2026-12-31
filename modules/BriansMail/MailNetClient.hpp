#pragma once
#include "MailEngine.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace bos::mail {

enum class SecurityMode : uint8_t {
    Plaintext   = 0, // No password is ever sent in this mode
    ImplicitTLS = 1, // Port 993 (IMAPS) or 465 (SMTPS)
    StartTLS    = 2  // Port 143 (IMAP) or 587 (SMTP)
};

struct ServerEndpoint {
    std::string host;
    uint16_t port{993};
    std::string username;
    std::string password;
    SecurityMode security{SecurityMode::ImplicitTLS};
    std::string ca_file{}; // Extra trusted certificate, for a private server
};

// Line-oriented TCP connection with optional TLS. The server certificate and host name
// are always verified. Every operation times out after 30 seconds without data.
class MailConnection {
public:
    MailConnection();
    ~MailConnection();
    MailConnection(const MailConnection&) = delete;
    MailConnection& operator=(const MailConnection&) = delete;

    bool connect_tcp(const std::string& host, uint16_t port);
    bool start_tls(const std::string& ca_file);
    [[nodiscard]] bool is_tls() const noexcept;
    bool send(std::string_view data);
    bool read_line(std::string& line);           // Without the line end
    bool read_bytes(size_t count, std::string& out);
    void close();
    [[nodiscard]] const std::string& error() const noexcept { return error_; }

private:
    struct Impl;
    bool fill();
    bool fail(std::string why) { error_ = std::move(why); return false; }

    std::unique_ptr<Impl> impl_;
    std::string buffer_;
    std::string error_;
};

class IMAPClient {
public:
    // The newest `max_messages` of INBOX, oldest first. Messages stay unread on the server.
    bool fetch_inbox(const ServerEndpoint& ep, std::vector<MailMessage>& out, uint32_t max_messages = 50);
    // Fetches and adds the messages the store does not have yet
    bool sync_inbox(const ServerEndpoint& ep, MailStoreDocument& store, uint32_t max_messages = 50);
    [[nodiscard]] const std::string& error() const noexcept { return error_; }

private:
    bool command(MailConnection& c, const std::string& text, const std::function<void(const std::string& line, const std::string& literal)>& on_line = {});
    int tag_{0};
    std::string error_;
};

class SMTPClient {
public:
    // Sends to every To, Cc and Bcc address. Fails if any recipient is refused.
    bool send_message(const ServerEndpoint& ep, const MailMessage& msg);
    // Message text as sent after DATA: leading dots doubled, "." line at the end
    [[nodiscard]] static std::string data_payload(const MailMessage& msg);
    [[nodiscard]] const std::string& error() const noexcept { return error_; }

private:
    int reply(MailConnection& c, std::string& text);
    bool expect(MailConnection& c, const std::string& cmd, int code, std::string* text = nullptr);
    std::string error_;
};

} // namespace bos::mail
