#include "MailNetClient.hpp"
#include "MimeCodec.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <mutex>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <wincrypt.h>
#else
  #include <csignal>
  #include <netdb.h>
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <unistd.h>
#endif

#if defined(BOS_HAS_OPENSSL)
  #include <openssl/err.h>
  #include <openssl/ssl.h>
  #include <openssl/x509v3.h>
  #if OPENSSL_VERSION_NUMBER < 0x10100000L
    #error "OpenSSL 1.1 or newer is required"
  #endif
#endif

namespace bos::mail {

namespace {
#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
void close_socket(Socket s) { ::closesocket(s); }
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
void close_socket(Socket s) { ::close(s); }
#endif

void init_network() {
    static std::once_flag once;
    std::call_once(once, [] {
#if defined(_WIN32)
        WSADATA data;
        (void)WSAStartup(MAKEWORD(2, 2), &data);
#else
        std::signal(SIGPIPE, SIG_IGN); // A dropped connection is an error code, not the end of the program
#endif
    });
}

void set_timeouts(Socket s, int seconds) {
#if defined(_WIN32)
    const DWORD t = static_cast<DWORD>(seconds) * 1000;
#else
    const timeval t{seconds, 0};
#endif
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof(t));
}

std::string upper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}
} // namespace

struct MailConnection::Impl {
    Socket fd{kNoSocket};
    std::string host;
#if defined(BOS_HAS_OPENSSL)
    SSL_CTX* ctx{nullptr};
    SSL* ssl{nullptr};
#endif
};

MailConnection::MailConnection() : impl_(std::make_unique<Impl>()) { init_network(); }
MailConnection::~MailConnection() { close(); }

bool MailConnection::connect_tcp(const std::string& host, uint16_t port) {
    close();
    impl_->host = host;
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (host.empty() || ::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) return fail("Unknown mail server: " + host);
    for (auto* a = found; a != nullptr && impl_->fd == kNoSocket; a = a->ai_next) {
        const Socket s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kNoSocket) continue;
        set_timeouts(s, 30);
#if defined(_WIN32)
        const auto len = static_cast<int>(a->ai_addrlen);
#else
        const auto len = a->ai_addrlen;
#endif
        if (::connect(s, a->ai_addr, len) == 0) impl_->fd = s;
        else close_socket(s);
    }
    ::freeaddrinfo(found);
    return impl_->fd != kNoSocket || fail("Could not connect to " + host + ":" + std::to_string(port));
}

#if defined(BOS_HAS_OPENSSL)
// OpenSSL looks for certificates where it was built, which does not exist on other computers
static void load_system_roots(SSL_CTX* ctx) {
#if defined(_WIN32)
    if (HCERTSTORE roots = CertOpenSystemStoreW(0, L"ROOT")) {
        X509_STORE* store = SSL_CTX_get_cert_store(ctx);
        for (PCCERT_CONTEXT c = nullptr; (c = CertEnumCertificatesInStore(roots, c)) != nullptr;) {
            const unsigned char* der = c->pbCertEncoded;
            if (X509* cert = d2i_X509(nullptr, &der, static_cast<long>(c->cbCertEncoded))) {
                X509_STORE_add_cert(store, cert);
                X509_free(cert);
            }
        }
        CertCloseStore(roots, 0);
    }
#elif defined(__APPLE__)
    SSL_CTX_load_verify_locations(ctx, "/etc/ssl/cert.pem", nullptr);
#else
    (void)ctx;
#endif
    ERR_clear_error();
}
#endif

bool MailConnection::start_tls(const std::string& ca_file) {
#if defined(BOS_HAS_OPENSSL)
    if (impl_->fd == kNoSocket) return fail("Not connected");
    // Anything received before the handshake came in the clear and must not be trusted after it
    if (!buffer_.empty()) return fail("Unexpected data before the TLS handshake");
    impl_->ctx = SSL_CTX_new(TLS_client_method());
    if (!impl_->ctx) return fail("TLS is not available");
    SSL_CTX_set_min_proto_version(impl_->ctx, TLS1_2_VERSION);
    SSL_CTX_set_verify(impl_->ctx, SSL_VERIFY_PEER, nullptr);
    SSL_CTX_set_default_verify_paths(impl_->ctx);
    load_system_roots(impl_->ctx);
  #if defined(_WIN32) && OPENSSL_VERSION_NUMBER >= 0x30200000L
    SSL_CTX_load_verify_store(impl_->ctx, "org.openssl.winstore://");
  #endif
    if (!ca_file.empty() && SSL_CTX_load_verify_locations(impl_->ctx, ca_file.c_str(), nullptr) != 1) return fail("Could not read the certificate " + ca_file);
    impl_->ssl = SSL_new(impl_->ctx);
    if (!impl_->ssl) return fail("TLS is not available");
    SSL_set_tlsext_host_name(impl_->ssl, impl_->host.c_str());
    X509_VERIFY_PARAM* expected = SSL_get0_param(impl_->ssl);
    if (X509_VERIFY_PARAM_set1_ip_asc(expected, impl_->host.c_str()) != 1 && X509_VERIFY_PARAM_set1_host(expected, impl_->host.c_str(), 0) != 1) {
        return fail("The server name cannot be checked"); // Never connect without this check
    }
    SSL_set_fd(impl_->ssl, static_cast<int>(impl_->fd));
    if (SSL_connect(impl_->ssl) != 1) {
        const long verify = SSL_get_verify_result(impl_->ssl);
        SSL_free(impl_->ssl);
        impl_->ssl = nullptr;
        return fail(verify == X509_V_OK ? "TLS handshake failed" : std::string("The server's certificate was refused: ") + X509_verify_cert_error_string(verify));
    }
    return true;
#else
    (void)ca_file;
    return fail("This build has no TLS support (OpenSSL)");
#endif
}

bool MailConnection::is_tls() const noexcept {
#if defined(BOS_HAS_OPENSSL)
    return impl_->ssl != nullptr;
#else
    return false;
#endif
}

bool MailConnection::send(std::string_view data) {
    if (impl_->fd == kNoSocket) return fail("Not connected");
    while (!data.empty()) {
        const int chunk = static_cast<int>(std::min<size_t>(data.size(), 16384));
        int n = -1;
#if defined(BOS_HAS_OPENSSL)
        if (impl_->ssl) n = SSL_write(impl_->ssl, data.data(), chunk);
        else
#endif
            n = static_cast<int>(::send(impl_->fd, data.data(), static_cast<size_t>(chunk), 0));
        if (n <= 0) return fail("Connection lost while sending");
        data.remove_prefix(static_cast<size_t>(n));
    }
    return true;
}

bool MailConnection::fill() {
    if (impl_->fd == kNoSocket) return fail("Not connected");
    char chunk[16384];
    int n = -1;
#if defined(BOS_HAS_OPENSSL)
    if (impl_->ssl) n = SSL_read(impl_->ssl, chunk, sizeof(chunk));
    else
#endif
        n = static_cast<int>(::recv(impl_->fd, chunk, sizeof(chunk), 0));
    if (n <= 0) return fail("The server closed the connection or did not answer");
    buffer_.append(chunk, static_cast<size_t>(n));
    return true;
}

bool MailConnection::read_line(std::string& line) {
    size_t searched = 0;
    while (true) {
        const size_t eol = buffer_.find('\n', searched);
        if (eol != std::string::npos) {
            line = buffer_.substr(0, eol);
            buffer_.erase(0, eol + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }
        searched = buffer_.size();
        if (searched > (1U << 20U)) return fail("The server sent an endless line");
        if (!fill()) return false;
    }
}

bool MailConnection::read_bytes(size_t count, std::string& out) {
    if (count > (256U << 20U)) return fail("Message too large");
    while (buffer_.size() < count) if (!fill()) return false;
    out = buffer_.substr(0, count);
    buffer_.erase(0, count);
    return true;
}

void MailConnection::close() {
#if defined(BOS_HAS_OPENSSL)
    if (impl_->ssl) { SSL_shutdown(impl_->ssl); SSL_free(impl_->ssl); impl_->ssl = nullptr; }
    if (impl_->ctx) { SSL_CTX_free(impl_->ctx); impl_->ctx = nullptr; }
#endif
    if (impl_->fd != kNoSocket) { close_socket(impl_->fd); impl_->fd = kNoSocket; }
    buffer_.clear();
}

// ---------------------------------------------------------------- IMAP

bool IMAPClient::command(MailConnection& c, const std::string& text, const std::function<void(const std::string&, const std::string&)>& on_line) {
    const std::string tag = "A" + std::to_string(++tag_);
    if (!c.send(tag + " " + text + "\r\n")) { error_ = c.error(); return false; }
    std::string line;
    while (c.read_line(line)) {
        if (line.starts_with(tag + " ")) {
            if (upper(line.substr(tag.size() + 1, 3)) == "OK " || upper(line.substr(tag.size() + 1)) == "OK") return true;
            error_ = "The mail server refused the request: " + line.substr(tag.size() + 1);
            return false;
        }
        // "... {123}" announces 123 raw bytes, after which the line goes on
        std::string literal;
        while (line.ends_with('}')) {
            const size_t open = line.rfind('{');
            if (open == std::string::npos) break;
            const std::string digits = line.substr(open + 1, line.size() - open - 2);
            if (digits.empty() || digits.size() > 9 || digits.find_first_not_of("0123456789") != std::string::npos) break;
            std::string rest;
            if (!c.read_bytes(std::stoul(digits), literal) || !c.read_line(rest)) { error_ = c.error(); return false; }
            line = line.substr(0, open) + rest;
        }
        if (on_line) on_line(line, literal);
    }
    error_ = c.error();
    return false;
}

bool IMAPClient::fetch_inbox(const ServerEndpoint& ep, std::vector<MailMessage>& out, uint32_t max_messages) {
    if (ep.security == SecurityMode::Plaintext) { error_ = "Refusing to send a password without TLS"; return false; }
    if ((ep.username + ep.password).find_first_of(std::string("\r\n\0", 3)) != std::string::npos) { error_ = "Invalid user name or password"; return false; }
    MailConnection c;
    const auto connection_failed = [&] { error_ = c.error(); return false; };
    std::string line;
    if (!c.connect_tcp(ep.host, ep.port)) return connection_failed();
    if (ep.security == SecurityMode::ImplicitTLS && !c.start_tls(ep.ca_file)) return connection_failed();
    if (!c.read_line(line)) return connection_failed();
    if (!line.starts_with("* OK")) { error_ = "Not an IMAP server: " + line; return false; }
    if (ep.security == SecurityMode::StartTLS && (!command(c, "STARTTLS") || !c.start_tls(ep.ca_file))) {
        if (!c.error().empty()) error_ = c.error();
        return false;
    }

    const auto quoted = [](const std::string& s) {
        std::string q = "\"";
        for (char ch : s) { if (ch == '"' || ch == '\\') q.push_back('\\'); q.push_back(ch); }
        return q + "\"";
    };
    if (!command(c, "LOGIN " + quoted(ep.username) + " " + quoted(ep.password))) return false;

    unsigned long exists = 0;
    if (!command(c, "SELECT INBOX", [&](const std::string& l, const std::string&) {
            if (l.starts_with("* ") && upper(l).ends_with(" EXISTS")) exists = std::strtoul(l.c_str() + 2, nullptr, 10);
        })) return false;

    if (exists > 0 && max_messages > 0) {
        const unsigned long first = exists > max_messages ? exists - max_messages + 1 : 1;
        // PEEK leaves the \Seen flag alone
        if (!command(c, "FETCH " + std::to_string(first) + ":" + std::to_string(exists) + " (FLAGS BODY.PEEK[])", [&](const std::string& l, const std::string& literal) {
                if (literal.empty()) return;
                MailMessage m = MIMEParser::parse_raw_rfc5322(literal);
                m.is_read = l.find("\\Seen") != std::string::npos;
                out.push_back(std::move(m));
            })) return false;
    }
    (void)c.send("A999 LOGOUT\r\n");
    return true;
}

bool IMAPClient::sync_inbox(const ServerEndpoint& ep, MailStoreDocument& store, uint32_t max_messages) {
    std::vector<MailMessage> fetched;
    if (!fetch_inbox(ep, fetched, max_messages)) return false;
    for (auto& m : fetched) if (!store.contains(m.message_id)) store.add_message(std::move(m));
    return true;
}

// ---------------------------------------------------------------- SMTP

int SMTPClient::reply(MailConnection& c, std::string& text) {
    text.clear();
    std::string line;
    while (c.read_line(line)) {
        if (line.size() < 3 || line.find_first_not_of("0123456789") < 3) break;
        text += line + "\n";
        if (line.size() == 3 || line[3] != '-') return std::atoi(line.substr(0, 3).c_str()); // "250-" lines continue
    }
    if (!c.error().empty()) error_ = c.error();
    return 0;
}

bool SMTPClient::expect(MailConnection& c, const std::string& cmd, int code, std::string* text) {
    std::string answer;
    if (!cmd.empty() && !c.send(cmd + "\r\n")) { error_ = c.error(); return false; }
    const int got = reply(c, answer);
    if (text) *text = answer;
    if (got / 10 == code / 10 && got != 0) return true; // 250 and 251 both mean accepted
    if (got != 0) error_ = "The mail server answered: " + answer.substr(0, answer.find('\n'));
    else if (error_.empty()) error_ = "Unexpected answer from the mail server";
    return false;
}

std::string SMTPClient::data_payload(const MailMessage& msg) {
    std::string raw = MIMEParser::build_rfc5322(msg);
    if (!raw.ends_with("\r\n")) raw += "\r\n";
    std::string out;
    out.reserve(raw.size() + 8);
    bool line_start = true;
    for (char c : raw) {
        if (line_start && c == '.') out.push_back('.');
        out.push_back(c);
        line_start = c == '\n';
    }
    return out + ".\r\n";
}

bool SMTPClient::send_message(const ServerEndpoint& ep, const MailMessage& msg) {
    error_.clear();
    const auto from = mime::addresses(msg.from);
    std::vector<std::string> to;
    for (const auto* list : {&msg.to, &msg.cc, &msg.bcc}) {
        for (auto& a : mime::addresses(*list)) if (std::find(to.begin(), to.end(), a) == to.end()) to.push_back(std::move(a));
    }
    if (from.size() != 1) { error_ = "The sender address is not valid"; return false; }
    if (to.empty()) { error_ = "There is no valid recipient address"; return false; }

    MailConnection c;
    const auto connection_failed = [&] { error_ = c.error(); return false; };
    std::string caps;
    if (!c.connect_tcp(ep.host, ep.port)) return connection_failed();
    if (ep.security == SecurityMode::ImplicitTLS && !c.start_tls(ep.ca_file)) return connection_failed();
    if (!expect(c, "", 220) || !expect(c, "EHLO localhost", 250, &caps)) return false;
    if (ep.security == SecurityMode::StartTLS) {
        if (!expect(c, "STARTTLS", 220)) return false;
        if (!c.start_tls(ep.ca_file)) return connection_failed();
        if (!expect(c, "EHLO localhost", 250, &caps)) return false;
    }
    if (!ep.password.empty()) {
        if (!c.is_tls()) { error_ = "Refusing to send a password without TLS"; return false; }
        const auto b64 = [](const std::string& s) { return mime::base64_encode({reinterpret_cast<const uint8_t*>(s.data()), s.size()}); };
        const std::string up = upper(caps);
        const size_t auth = up.find("AUTH");
        const std::string methods = auth == std::string::npos ? "" : up.substr(auth, up.find('\n', auth) - auth);
        if (methods.find("PLAIN") != std::string::npos || methods.find("LOGIN") == std::string::npos) {
            if (!expect(c, "AUTH PLAIN " + b64(std::string(1, '\0') + ep.username + std::string(1, '\0') + ep.password), 235)) return false;
        } else if (!expect(c, "AUTH LOGIN", 334) || !expect(c, b64(ep.username), 334) || !expect(c, b64(ep.password), 235)) {
            return false;
        }
    }
    if (!expect(c, "MAIL FROM:<" + from[0] + ">", 250)) return false;
    for (const auto& a : to) if (!expect(c, "RCPT TO:<" + a + ">", 250)) return false;
    if (!expect(c, "DATA", 354)) return false;
    if (!c.send(data_payload(msg))) return connection_failed();
    if (!expect(c, "", 250)) return false;
    (void)c.send("QUIT\r\n");
    return true;
}

} // namespace bos::mail
