#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bos::core {

using PropertyMap = std::map<std::string, std::string>;

// Little-endian binary writer shared by all .bos document formats
class ByteWriter {
public:
    void bytes(std::string_view raw) { out_.insert(out_.end(), raw.begin(), raw.end()); }
    void bytes(std::span<const uint8_t> raw) { out_.insert(out_.end(), raw.begin(), raw.end()); }
    void u8(uint8_t v) { out_.push_back(v); }
    void u32(uint32_t v) { integer(v, 4); }
    void u64(uint64_t v) { integer(v, 8); }
    void f32(float v) { uint32_t b = 0; std::memcpy(&b, &v, 4); u32(b); }
    void f64(double v) { uint64_t b = 0; std::memcpy(&b, &v, 8); u64(b); }
    void str(std::string_view s) { u32(static_cast<uint32_t>(s.size())); bytes(s); }
    void blob(std::span<const uint8_t> b) { u32(static_cast<uint32_t>(b.size())); bytes(b); }
    void props(const PropertyMap& m) {
        u32(static_cast<uint32_t>(m.size()));
        for (const auto& [k, v] : m) { str(k); str(v); }
    }
    [[nodiscard]] std::vector<uint8_t> take() { return std::move(out_); }

private:
    void integer(uint64_t v, int n) { for (int i = 0; i < n; ++i) out_.push_back(static_cast<uint8_t>(v >> (8 * i))); }
    std::vector<uint8_t> out_;
};

// Bounds-checked reader: every call returns false once the data has run out
class ByteReader {
public:
    explicit ByteReader(std::span<const uint8_t> data) : data_(data) {}

    [[nodiscard]] size_t remaining() const noexcept { return data_.size() - pos_; }
    [[nodiscard]] bool magic(std::string_view m) {
        if (remaining() < m.size() || std::memcmp(data_.data() + pos_, m.data(), m.size()) != 0) return false;
        pos_ += m.size();
        return true;
    }
    [[nodiscard]] bool u8(uint8_t& v) { uint64_t x = 0; if (!integer(x, 1)) return false; v = static_cast<uint8_t>(x); return true; }
    [[nodiscard]] bool u32(uint32_t& v) { uint64_t x = 0; if (!integer(x, 4)) return false; v = static_cast<uint32_t>(x); return true; }
    [[nodiscard]] bool u64(uint64_t& v) { return integer(v, 8); }
    [[nodiscard]] bool f32(float& v) { uint32_t b = 0; if (!u32(b)) return false; std::memcpy(&v, &b, 4); return true; }
    [[nodiscard]] bool f64(double& v) { uint64_t b = 0; if (!u64(b)) return false; std::memcpy(&v, &b, 8); return true; }
    [[nodiscard]] bool str(std::string& s) {
        std::span<const uint8_t> raw;
        if (!section(raw)) return false;
        s.assign(raw.begin(), raw.end());
        return true;
    }
    [[nodiscard]] bool blob(std::vector<uint8_t>& b) {
        std::span<const uint8_t> raw;
        if (!section(raw)) return false;
        b.assign(raw.begin(), raw.end());
        return true;
    }
    // Length-prefixed view into the data
    [[nodiscard]] bool section(std::span<const uint8_t>& out) {
        uint32_t n = 0;
        if (!u32(n) || n > remaining()) return false;
        out = data_.subspan(pos_, n);
        pos_ += n;
        return true;
    }
    [[nodiscard]] bool props(PropertyMap& m) {
        uint32_t n = 0;
        if (!u32(n) || n > remaining() / 8) return false;
        for (uint32_t i = 0; i < n; ++i) {
            std::string k, v;
            if (!str(k) || !str(v)) return false;
            m.insert_or_assign(std::move(k), std::move(v));
        }
        return true;
    }

private:
    bool integer(uint64_t& v, size_t n) {
        if (remaining() < n) return false;
        v = 0;
        for (size_t i = 0; i < n; ++i) v |= static_cast<uint64_t>(data_[pos_ + i]) << (8 * i);
        pos_ += n;
        return true;
    }
    std::span<const uint8_t> data_;
    size_t pos_{0};
};

} // namespace bos::core
