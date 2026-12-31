#include "CryptoBox.hpp"
#include <algorithm>
#include <array>
#include <memory>

#if defined(BOS_HAS_OPENSSL)
  #include <openssl/evp.h>
  #include <openssl/rand.h>
#endif

namespace bos::core {

#if defined(BOS_HAS_OPENSSL)
namespace {
constexpr size_t kSalt = 16, kNonce = 12, kTag = 16, kHeader = kSalt + kNonce + kTag;
using Ctx = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

bool derive_key(std::string_view password, const uint8_t* salt, std::array<uint8_t, 32>& key) {
    return EVP_PBE_scrypt(password.data(), password.size(), salt, kSalt, 1U << 15U, 8, 1, 64U << 20U, key.data(), key.size()) == 1;
}
} // namespace

bool CryptoBox::available() noexcept { return true; }

std::optional<std::vector<uint8_t>> CryptoBox::seal(std::string_view password, std::span<const uint8_t> plain) {
    std::vector<uint8_t> out(kHeader + plain.size());
    std::array<uint8_t, 32> key{};
    if (password.empty() || RAND_bytes(out.data(), static_cast<int>(kSalt + kNonce)) != 1 || !derive_key(password, out.data(), key)) return std::nullopt;
    const Ctx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int n = 0;
    const bool ok = ctx && EVP_EncryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr, key.data(), out.data() + kSalt) == 1 &&
                    EVP_EncryptUpdate(ctx.get(), out.data() + kHeader, &n, plain.data(), static_cast<int>(plain.size())) == 1 &&
                    EVP_EncryptFinal_ex(ctx.get(), out.data() + kHeader + n, &n) == 1 &&
                    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_GET_TAG, kTag, out.data() + kSalt + kNonce) == 1;
    OPENSSL_cleanse(key.data(), key.size());
    return ok ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<std::vector<uint8_t>> CryptoBox::open(std::string_view password, std::span<const uint8_t> box) {
    if (box.size() < kHeader || password.empty()) return std::nullopt;
    std::array<uint8_t, 32> key{};
    if (!derive_key(password, box.data(), key)) return std::nullopt;
    std::array<uint8_t, kTag> tag{};
    std::copy_n(box.data() + kSalt + kNonce, kTag, tag.data());
    std::vector<uint8_t> out(box.size() - kHeader);
    uint8_t spare = 0; // A valid pointer for an empty message
    uint8_t* dst = out.empty() ? &spare : out.data();
    const Ctx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int n = 0;
    const bool ok = ctx && EVP_DecryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr, key.data(), box.data() + kSalt) == 1 &&
                    EVP_DecryptUpdate(ctx.get(), dst, &n, box.data() + kHeader, static_cast<int>(out.size())) == 1 &&
                    EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_TAG, kTag, tag.data()) == 1 &&
                    EVP_DecryptFinal_ex(ctx.get(), dst + n, &n) == 1;
    OPENSSL_cleanse(key.data(), key.size());
    return ok ? std::optional(std::move(out)) : std::nullopt;
}
#else
bool CryptoBox::available() noexcept { return false; }
std::optional<std::vector<uint8_t>> CryptoBox::seal(std::string_view, std::span<const uint8_t>) { return std::nullopt; }
std::optional<std::vector<uint8_t>> CryptoBox::open(std::string_view, std::span<const uint8_t>) { return std::nullopt; }
#endif

} // namespace bos::core
