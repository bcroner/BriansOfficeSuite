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

namespace bos::mail {

struct ServerEndpoint {
    std::string host;
    uint16_t port{143};
    std::string username;
    std::string password;
};

class BareMetalSocket {
public:
    ~BareMetalSocket() { close_socket(); }

    bool connect_tcp(const std::string& host, uint16_t port) {
#if defined(BOS_HAS_POSIX_SOCKETS)
        close_socket();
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

    bool send_line(std::string_view line) {
#if defined(BOS_HAS_POSIX_SOCKETS)
        if (fd_ < 0) return false;
        std::string payload(line);
        if (!payload.ends_with("\r\n")) payload += "\r\n";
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
#if defined(BOS_HAS_POSIX_SOCKETS)
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
#endif
    }

private:
    int fd_{-1};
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
        (void)sock_.recv_chunk();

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
        if (sock_.recv_chunk().find("220") == std::string::npos) return false;

        if (!sock_.send_line("EHLO briansofficesuite.local\r\n")) return false;
        if (sock_.recv_chunk().find("250") == std::string::npos) return false;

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
