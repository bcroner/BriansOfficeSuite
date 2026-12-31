#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bos::mail {

// Transfer encodings, charsets, dates and address lists used by RFC 5322 / MIME mail
namespace mime {

[[nodiscard]] std::string base64_encode(std::span<const uint8_t> data, size_t line_length = 0);
[[nodiscard]] std::string base64_decode(std::string_view text);
[[nodiscard]] std::string quoted_printable_encode(std::string_view text);
[[nodiscard]] std::string quoted_printable_decode(std::string_view text);

// UTF-8 from UTF-8, US-ASCII, ISO-8859-1 or Windows-1252 bytes; other charsets are passed through
[[nodiscard]] std::string to_utf8(std::string bytes, std::string_view charset);
// "=?UTF-8?B?...?=" words <-> UTF-8
[[nodiscard]] std::string decode_header(std::string_view raw);
[[nodiscard]] std::string encode_header(std::string_view utf8);

[[nodiscard]] std::optional<uint64_t> parse_date_ms(std::string_view rfc5322_date);
[[nodiscard]] std::string format_date(uint64_t unix_ms); // Always in UTC

// "Ann <ann@x.org>, bob@y.org" -> bare addresses; malformed entries are dropped
[[nodiscard]] std::vector<std::string> addresses(std::string_view list);

} // namespace mime
} // namespace bos::mail
