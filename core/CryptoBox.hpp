#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace bos::core {

// Password-based authenticated encryption: ChaCha20-Poly1305 with a key derived by
// scrypt (N=2^15, r=8, p=1) from the password and a random salt. Output layout:
// salt[16] nonce[12] tag[16] ciphertext. Needs OpenSSL; without it both calls fail,
// so nothing is ever stored in the clear by accident.
class CryptoBox {
public:
    [[nodiscard]] static bool available() noexcept;
    [[nodiscard]] static std::optional<std::vector<uint8_t>> seal(std::string_view password, std::span<const uint8_t> plain);
    // Fails on a wrong password and on any modified byte
    [[nodiscard]] static std::optional<std::vector<uint8_t>> open(std::string_view password, std::span<const uint8_t> box);
};

} // namespace bos::core
