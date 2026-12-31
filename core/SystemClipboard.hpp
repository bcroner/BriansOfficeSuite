#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#if !defined(_WIN32)
  #include <fcntl.h>
  #include <sys/mman.h>
  #include <unistd.h>
#else
  #define popen _popen
  #define pclose _pclose
#endif

namespace bos::core {

// Cross-platform clipboard supporting macOS pbcopy/pbpaste, Linux xclip/wl-copy,
// and a zero-dependency TriadOS POSIX shared-memory IPC clipboard (/bos_triad_clip0).
class SystemClipboard {
public:
    static constexpr size_t kMaxShmBytes = 65536;

    // The window provides the desktop clipboard directly; without one, the helper
    // programs below are used.
    static inline std::function<bool(const std::string&)> copy_hook;
    static inline std::function<std::string()> paste_hook;

    static bool copy_text(std::string_view text) {
        if (copy_hook) return copy_hook(std::string(text));
        write_shm_clipboard(text);
#if defined(__APPLE__)
        return run_pipe_write("pbcopy", text);
#elif defined(__linux__) && !defined(__TRIADOS__)
        if (run_pipe_write("wl-copy 2>/dev/null", text)) return true;
        return run_pipe_write("xclip -selection clipboard 2>/dev/null", text);
#else
        return true;
#endif
    }

    [[nodiscard]] static std::string paste_text() {
        if (paste_hook) return paste_hook();
#if defined(__APPLE__)
        if (auto s = run_pipe_read("pbpaste"); !s.empty()) return s;
#elif defined(__linux__) && !defined(__TRIADOS__)
        if (auto s = run_pipe_read("wl-paste --no-newline 2>/dev/null"); !s.empty()) return s;
        if (auto s = run_pipe_read("xclip -o -selection clipboard 2>/dev/null"); !s.empty()) return s;
#endif
        return read_shm_clipboard();
    }

    static void write_shm_clipboard(std::string_view text) noexcept {
#if defined(_WIN32)
        win_clip_fallback_ = std::string(text);
        return;
#else
        const size_t len = std::min(text.size(), kMaxShmBytes - sizeof(uint32_t));
        int fd = ::shm_open("/bos_triad_clip0", O_CREAT | O_RDWR, 0600);
        if (fd < 0) return;
        if (::ftruncate(fd, static_cast<off_t>(kMaxShmBytes)) == 0) {
            void* ptr = ::mmap(nullptr, kMaxShmBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (ptr != MAP_FAILED) {
                const uint32_t ulen = static_cast<uint32_t>(len);
                std::memcpy(ptr, &ulen, sizeof(uint32_t));
                if (len > 0) {
                    std::memcpy(static_cast<char*>(ptr) + sizeof(uint32_t), text.data(), len);
                }
                ::munmap(ptr, kMaxShmBytes);
            }
        }
        ::close(fd);
#endif
    }

    [[nodiscard]] static std::string read_shm_clipboard() {
#if defined(_WIN32)
        return win_clip_fallback_;
#else
        int fd = ::shm_open("/bos_triad_clip0", O_RDONLY, 0600);
        if (fd < 0) return {};
        std::string out;
        void* ptr = ::mmap(nullptr, kMaxShmBytes, PROT_READ, MAP_SHARED, fd, 0);
        if (ptr != MAP_FAILED) {
            uint32_t ulen = 0;
            std::memcpy(&ulen, ptr, sizeof(uint32_t));
            if (ulen > 0 && ulen <= (kMaxShmBytes - sizeof(uint32_t))) {
                out.assign(static_cast<const char*>(ptr) + sizeof(uint32_t), ulen);
            }
            ::munmap(ptr, kMaxShmBytes);
        }
        ::close(fd);
        return out;
#endif
    }

private:
#if defined(_WIN32)
    static inline std::string win_clip_fallback_;
#endif
    static bool run_pipe_write(const char* cmd, std::string_view data) {
        FILE* p = popen(cmd, "w");
        if (!p) return false;
        const size_t written = std::fwrite(data.data(), 1, data.size(), p);
        return pclose(p) == 0 && written == data.size();
    }

    [[nodiscard]] static std::string run_pipe_read(const char* cmd) {
        FILE* p = popen(cmd, "r");
        if (!p) return {};
        std::array<char, 512> buf{};
        std::string out;
        while (std::fgets(buf.data(), static_cast<int>(buf.size()), p) != nullptr) {
            out += buf.data();
        }
        if (pclose(p) != 0) return {};
        return out;
    }
};

} // namespace bos::core
