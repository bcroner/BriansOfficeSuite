#include "MailEngine.hpp"
#include "MailNetClient.hpp"
#include "MailPreviewRenderer.hpp"
#include "MimeCodec.hpp"
#include "check.hpp"
using namespace bos::mail;

TEST(mime_message_with_everything) {
    const std::string raw =
        "Received: by x\r\nDate: Thu, 31 Dec 2026 03:30:00 -0800 (PST)\r\nFrom: =?iso-8859-1?Q?J=F6rg_M?= <jorg@example.org>\r\n"
        "To: \"Croner, Brian\" <brian@example.org>,\r\n second@example.org\r\nSubject: =?UTF-8?B?w5xiZXI=?=\r\n =?UTF-8?Q?_uns?=\r\nMessage-ID: <m1@example.org>\r\n"
        "References: <r1@x> <r2@x>\r\nMIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=\"out er\"\r\n\r\npreamble\r\n--out er\r\n"
        "Content-Type: multipart/alternative; boundary=in\r\n\r\n--in\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\nCaf=C3=A9 a long=\r\n line\r\n--in\r\n"
        "Content-Type: text/html\r\n\r\n<p>Caf&amp;</p>\r\n--in--\r\n--out er\r\nContent-Type: application/pdf; name=\"x.pdf\"\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment;\r\n filename*=UTF-8''r%C3%A9sum%C3%A9.pdf\r\n\r\nAAEC\r\n/w==\r\n--out er--\r\nepilogue";
    const auto m = MIMEParser::parse_raw_rfc5322(raw);
    CHECK_EQ(m.from, "J\xC3\xB6rg M <jorg@example.org>");
    CHECK_EQ(m.subject, "\xC3\x9C" "ber uns");
    CHECK_EQ(m.body_plain, "Caf\xC3\xA9 a long line");
    CHECK_EQ(m.body_html, "<p>Caf&amp;</p>");
    CHECK_EQ(m.in_reply_to, "<r2@x>");
    CHECK_EQ(m.timestamp_unix_ms, uint64_t{1798716600000});
    CHECK_EQ(m.attachments.size(), size_t{1});
    CHECK_EQ(m.attachments[0].filename, "r\xC3\xA9sum\xC3\xA9.pdf");
    CHECK(m.attachments[0].data == std::vector<uint8_t>({0, 1, 2, 255}));
    const auto to = mime::addresses(m.to);
    CHECK(to == std::vector<std::string>({"brian@example.org", "second@example.org"}));
}

TEST(build_and_parse_again) {
    MailMessage m;
    m.from = "Zo\xC3\xAB <zoe@example.org>"; m.to = "a@example.org, \"B, C\" <b@example.org>"; m.cc = "c@example.org"; m.bcc = "secret@example.org";
    m.subject = "Gr\xC3\xBC\xC3\x9F" "e \xE2\x80\x94 a rather long subject line that needs more than one encoded word";
    m.body_plain = "Line one\n.leading dot\nFrom here = there \nna\xC3\xAFve " + std::string(200, 'x');
    m.in_reply_to = "<q@x>";
    m.attachments.push_back({"data.bin", "application/octet-stream", std::vector<uint8_t>(500, 0xAB)});
    const std::string raw = MIMEParser::build_rfc5322(m);
    CHECK(raw.find("secret@") == std::string::npos); // Bcc must never go out
    CHECK(MIMEParser::build_rfc5322(m, true).find("Bcc: secret@") != std::string::npos);
    size_t longest = 0, start = 0;
    for (size_t i = 0; i < raw.size(); ++i) if (raw[i] == '\n') { longest = std::max(longest, i - start); start = i + 1; }
    CHECK(longest <= 100);
    const auto r = MIMEParser::parse_raw_rfc5322(raw);
    CHECK_EQ(r.subject, m.subject);
    CHECK_EQ(r.from, m.from);
    CHECK_EQ(r.body_plain, m.body_plain);
    CHECK(mime::addresses(r.to) == mime::addresses(m.to));
    CHECK(r.attachments.size() == 1 && r.attachments[0].data == m.attachments[0].data);
}

TEST(headers_cannot_be_injected) {
    MailMessage m;
    m.from = "a@x.org\r\nBcc: evil@x.org"; m.to = "b@x.org"; m.subject = "Hi\r\nX-Evil: 1\n\nbody"; m.body_plain = "ok";
    m.attachments.push_back({"a\"\r\nX-Evil: 2", "text/plain\r\nX-Evil: 3", {1}});
    const std::string raw = MIMEParser::build_rfc5322(m);
    CHECK(raw.find("\nX-Evil") == std::string::npos && raw.find("\nBcc") == std::string::npos);
}

TEST(smtp_payload_is_dot_stuffed) {
    MailMessage m;
    m.from = "a@x.org"; m.to = "b@x.org"; m.subject = "s"; m.body_plain = "one\n.\ntwo\n..three";
    const std::string p = SMTPClient::data_payload(m);
    CHECK(p.find("one\r\n..\r\ntwo\r\n...three") != std::string::npos);
    CHECK(p.ends_with("\r\n.\r\n") && p.find("\r\n.\r\n") == p.size() - 5);
}

TEST(passwords_need_tls) {
    IMAPClient imap;
    std::vector<MailMessage> out;
    CHECK(!imap.fetch_inbox({"127.0.0.1", 1, "u", "p", SecurityMode::Plaintext}, out));
    CHECK(imap.error().find("TLS") != std::string::npos);
}

TEST(broken_mail_is_survived) {
    const std::string base = "Content-Type: multipart/mixed; boundary=b\n\n--b\nContent-Type: text/plain; charset=\"\nContent-Transfer-Encoding: base64\n\n!!!=\n--b\n--b--";
    for (size_t n = 0; n <= base.size(); ++n) (void)MIMEParser::parse_raw_rfc5322(base.substr(0, n));
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += "Content-Type: multipart/mixed; boundary=b" + std::to_string(i) + "\n\n--b" + std::to_string(i) + "\n";
    (void)MIMEParser::parse_raw_rfc5322(deep);
    for (const char* s : {"=?", "=?a?b", "=?utf-8?B?", "=?utf-8?Q?=G?=", "=?x?B?AAA?= =?"}) (void)mime::decode_header(s);
    CHECK_EQ(mime::decode_header("100 =? 5"), "100 =? 5");
}

TEST(preview_tells_text_from_html) {
    CHECK_EQ(MailPreviewRenderer::render_body("a < b and c > d")[0].text, "a < b and c > d");
    const auto lines = MailPreviewRenderer::render_body("<html><style>p{color:red}</style><p>One &amp; two</p><ul><li>x</li></ul></html>");
    std::string all;
    for (const auto& l : lines) all += l.text + "|";
    CHECK(all.find("One & two") != std::string::npos && all.find("color") == std::string::npos);
}
