#pragma once
#include "MailEngine.hpp"
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <sys/socket.h>
  #include <unistd.h>
  #define BOS_HAS_POSIX_SOCKETS 1
#endif

#if __has_include(<openssl/ssl.h>) && __has_include(<openssl/err.h>)
  #include <openssl/ssl.h>
  #include <openssl/err.h>
  #define BOS_HAS_OPENSSL 1
#endif

namespace bos::mail {

enum class SecurityMode : uint8_t {
    Plaintext   = 0,
    ImplicitTLS = 1, // Port 993 (IMAPS) or 465 (SMTPS)
    StartTLS    = 2  // Port 143 (IMAP) or 587 (SMTP)
};

struct ServerEndpoint {
    std::string host;
    uint16_t port{993};
    std::string username;
    std::string password;
    SecurityMode security{SecurityMode::ImplicitTLS};
};

class BareMetalSocket {
public:
    ~BareMetalSocket() { close_socket(); }

    bool connect_tcp(const std::string& host, uint16_t port) {
#if defined(BOS_HAS_POSIX_SOCKETS)
        close_socket();
        host_ = host;
        struct addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;

        struct addrinfo* res = nullptr;
        const std::string port_str = std::to_string(port);
        if (getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res) != 0) return false;

        for (auto* rp = res; rp != nullptr; rp = rp->ai_next) {
            fd_ = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
            if (fd_ < 0) continue;
            if (::connect(fd_, rp->ai_addr, rp->ai_addrlen) == 0) {
                freeaddrinfo(res);
                return true;
            }
            ::close(fd_);
            fd_ = -1;
        }
        freeaddrinfo(res);
#else
        (void)host; (void)port;
#endif
        return false;
    }

    // Upgrades an active TCP socket to encrypted TLS 1.2/1.3 with SNI
    bool upgrade_to_tls() {
#if defined(BOS_HAS_POSIX_SOCKETS) && defined(BOS_HAS_OPENSSL)
        if (fd_ < 0) return false;
        if (tls_active_) return true;

        SSL_library_init();
        SSL_load_error_strings();
        ctx_ = SSL_CTX_new(TLS_client_method());
        if (!ctx_) return false;

        SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION);
        ssl_ = SSL_new(ctx_);
        if (!ssl_) {
            SSL_CTX_free(ctx_);
            ctx_ = nullptr;
            return false;
        }

        if (!host_.empty()) {
            SSL_set_tlsext_host_name(ssl_, host_.c_str());
        }
        SSL_set_fd(ssl_, fd_);
        if (SSL_connect(ssl_) <= 0) {
            SSL_free(ssl_);
            SSL_CTX_free(ctx_);
            ssl_ = nullptr;
            ctx_ = nullptr;
            return false;
        }
        tls_active_ = true;
        return true;
#else
        return false;
#endif
    }

    [[nodiscard]] bool is_tls_encrypted() const noexcept { return tls_active_; }

    bool send_line(std::string_view line) {
#if defined(BOS_HAS_POSIX_SOCKETS)
        if (fd_ < 0) return false;
        std::string payload(line);
        if (!payload.ends_with("\r\n")) payload += "\r\n";

#if defined(BOS_HAS_OPENSSL)
        if (tls_active_ && ssl_) {
            const int written = SSL_write(ssl_, payload.data(), static_cast<int>(payload.size()));
            return written == static_cast<int>(payload.size());
        }
#endif
        const ssize_t sent = ::send(fd_, payload.data(), payload.size(), 0);
        return sent == static_cast<ssize_t>(payload.size());
#else
        (void)line;
        return false;
#endif
    }

    [[nodiscard]] std::string recv_chunk(size_t max_bytes = 8192) {
#if defined(BOS_HAS_POSIX_SOCKETS)
        if (fd_ < 0) return {};
        std::string buf(max_bytes, '\0');

#if defined(BOS_HAS_OPENSSL)
        if (tls_active_ && ssl_) {
            const int n = SSL_read(ssl_, buf.data(), static_cast<int>(buf.size()));
            if (n <= 0) return {};
            buf.resize(static_cast<size_t>(n));
            return buf;
        }
#endif
        const ssize_t n = ::recv(fd_, buf.data(), buf.size(), 0);
        if (n <= 0) return {};
        buf.resize(static_cast<size_t>(n));
        return buf;
#else
        (void)max_bytes;
        return {};
#endif
    }

    void close_socket() {
#if defined(BOS_HAS_OPENSSL)
        if (ssl_) {
            SSL_shutdown(ssl_);
            SSL_free(ssl_);
            ssl_ = nullptr;
        }
        if (ctx_) {
            SSL_CTX_free(ctx_);
            ctx_ = nullptr;
        }
#endif
        tls_active_ = false;
#if defined(BOS_HAS_POSIX_SOCKETS)
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
#endif
    }

private:
    int fd_{-1};
    std::string host_;
    bool tls_active_{false};
#if defined(BOS_HAS_OPENSSL)
    SSL_CTX* ctx_{nullptr};
    SSL* ssl_{nullptr};
#endif
};

class IMAPClient {
public:
    [[nodiscard]] static std::string format_login_cmd(uint32_t tag, std::string_view user, std::string_view pass) {
        return "A" + std::to_string(tag) + " LOGIN \"" + std::string(user) + "\" \"" + std::string(pass) + "\"\r\n";
    }

    [[nodiscard]] static std::string format_select_cmd(uint32_t tag, std::string_view mailbox = "INBOX") {
        return "A" + std::to_string(tag) + " SELECT " + std::string(mailbox) + "\r\n";
    }

    [[nodiscard]] static std::string format_fetch_rfc822_cmd(uint32_t tag, uint32_t seq_num) {
        return "A" + std::to_string(tag) + " FETCH " + std::to_string(seq_num) + " (RFC822)\r\n";
    }

    bool sync_inbox(const ServerEndpoint& ep, MailStoreDocument& store, uint32_t max_messages = 25) {
        if (!sock_.connect_tcp(ep.host, ep.port)) return false;

        if (ep.security == SecurityMode::ImplicitTLS) {
            if (!sock_.upgrade_to_tls()) return false;
        }

        (void)sock_.recv_chunk(); // Server greeting

        if (ep.security == SecurityMode::StartTLS) {
            if (!sock_.send_line("A0 STARTTLS\r\n")) return false;
            if (sock_.recv_chunk().find("A0 OK") == std::string::npos) return false;
            if (!sock_.upgrade_to_tls()) return false;
        }

        if (!sock_.send_line(format_login_cmd(1, ep.username, ep.password))) return false;
        if (sock_.recv_chunk().find("A1 OK") == std::string::npos) return false;

        if (!sock_.send_line(format_select_cmd(2, "INBOX"))) return false;
        if (sock_.recv_chunk().find("A2 OK") == std::string::npos) return false;

        for (uint32_t seq = 1; seq <= max_messages; ++seq) {
            const uint32_t tag = 10 + seq;
            if (!sock_.send_line(format_fetch_rfc822_cmd(tag, seq))) break;
            std::string resp = sock_.recv_chunk(65536);
            if (resp.find("A" + std::to_string(tag) + " NO") != std::string::npos ||
                resp.find("A" + std::to_string(tag) + " BAD") != std::string::npos) {
                break;
            }
            const size_t body_start = resp.find("\r\n");
            if (body_start != std::string::npos) {
                store.ingest_raw_mime(std::string_view(resp).substr(body_start + 2));
            }
        }

        sock_.send_line("A999 LOGOUT\r\n");
        sock_.close_socket();
        return true;
    }

private:
    BareMetalSocket sock_;
};

class SMTPClient {
public:
    [[nodiscard]] static std::string build_rfc5322_payload(const MailMessage& msg) {
        std::string out;
        out += "Message-ID: " + (msg.message_id.empty() ? "<outbound@bos.local>" : msg.message_id) + "\r\n";
        out += "From: " + msg.from + "\r\n";
        out += "To: " + msg.to + "\r\n";
        out += "Subject: " + msg.subject + "\r\n";
        out += "MIME-Version: 1.0\r\n";
        out += "Content-Type: text/plain; charset=UTF-8\r\n\r\n";
        out += msg.body_plain + "\r\n.\r\n";
        return out;
    }

    bool send_message(const ServerEndpoint& ep, const MailMessage& msg) {
        if (!sock_.connect_tcp(ep.host, ep.port)) return false;

        if (ep.security == SecurityMode::ImplicitTLS) {
            if (!sock_.upgrade_to_tls()) return false;
        }

        if (sock_.recv_chunk().find("220") == std::string::npos) return false;

        if (!sock_.send_line("EHLO briansofficesuite.local\r\n")) return false;
        if (sock_.recv_chunk().find("250") == std::string::npos) return false;

        if (ep.security == SecurityMode::StartTLS) {
            if (!sock_.send_line("STARTTLS\r\n")) return false;
            if (sock_.recv_chunk().find("220") == std::string::npos) return false;
            if (!sock_.upgrade_to_tls()) return false;
            if (!sock_.send_line("EHLO briansofficesuite.local\r\n")) return false;
            if (sock_.recv_chunk().find("250") == std::string::npos) return false;
        }

        if (!sock_.send_line("MAIL FROM:<" + msg.from + ">\r\n")) return false;
        if (sock_.recv_chunk().find("250") == std::string::npos) return false;

        if (!sock_.send_line("RCPT TO:<" + msg.to + ">\r\n")) return false;
        if (sock_.recv_chunk().find("250") == std::string::npos) return false;

        if (!sock_.send_line("DATA\r\n")) return false;
        if (sock_.recv_chunk().find("354") == std::string::npos) return false;

        if (!sock_.send_line(build_rfc5322_payload(msg))) return false;
        const bool ok = (sock_.recv_chunk().find("250") != std::string::npos);

        sock_.send_line("QUIT\r\n");
        sock_.close_socket();
        return ok;
    }

private:
    BareMetalSocket sock_;
};

} // namespace bos::mail
