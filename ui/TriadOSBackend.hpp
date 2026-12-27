#pragma once
#include <algorithm>
#include <atomic>
#if !defined(_WIN32)
  #include <fcntl.h>
  #include <sys/mman.h>
  #include <sys/stat.h>
  #include <unistd.h>
#else
  #include <vector>
#endif
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <queue>
#include <string_view>
#include <utility>
#include <vector>
#include "SlideDeck.hpp"
#include "MermaidLayout.hpp"
#include "TriadFont8x16.hpp"
#include "SheetChart.hpp"

#if defined(__TRIADOS__)
  #if __has_include(<triados/compositor.h>)
    #include <triados/compositor.h>
    #define BOS_TRIADOS_SYS_HEADERS 1
  #endif
#endif

namespace bos::ui {

enum class TriadEventKind : uint8_t {
    None          = 0,
    Quit          = 1,
    SwitchApp     = 2,
    NextSlide     = 3,
    PrevSlide     = 4,
    PointerClick  = 5,
    CharInput     = 6,
    Backspace     = 7,
    Enter         = 8,
    CursorLeft    = 9,
    CursorRight   = 10,
    CursorUp      = 11,
    CursorDown    = 12,
    PointerMove   = 13,
    PointerUp     = 14,
    WindowResize  = 15
};

struct TriadWindowEvent {
    TriadEventKind kind{TriadEventKind::None};
    uint8_t app_index{0};
    int32_t pointer_x{0};
    int32_t pointer_y{0};
    char ascii_char{0};
    uint32_t new_width{0};
    uint32_t new_height{0};
};

class TriadHitTester {
public:
    [[nodiscard]] static std::optional<uint8_t> hit_ribbon_tab(int32_t px, int32_t py) noexcept {
        if (py < 6 || py > 42) return std::nullopt;
        for (uint8_t t = 0; t < 4; ++t) {
            const int32_t tab_x0 = static_cast<int32_t>(t) * 140 + 8;
            const int32_t tab_x1 = tab_x0 + 132;
            if (px >= tab_x0 && px <= tab_x1) {
                return t;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] static std::optional<std::pair<uint32_t, size_t>> hit_sheet_cell(int32_t px, int32_t py) noexcept {
        if (px < 28 || py < 96) return std::nullopt;
        const int32_t rel_x = px - 28;
        const int32_t rel_y = py - 96;
        const uint32_t col = static_cast<uint32_t>(rel_x / 150);
        const size_t row = static_cast<size_t>(rel_y / 28);
        if (col >= 6 || row >= 10) return std::nullopt;
        if ((rel_x % 150) > 148 || (rel_y % 28) > 26) return std::nullopt;
        return std::make_pair(col, row);
    }

    [[nodiscard]] static int hit_slide_nav_button(int32_t px, int32_t py) noexcept {
        if (py >= 60 && py <= 88) {
            if (px >= 980 && px <= 1060) return -1;
            if (px >= 1070 && px <= 1150) return 1;
        }
        return 0;
    }

    [[nodiscard]] static std::optional<size_t> hit_slide_element(
        const bos::slides::Slide& slide,
        float px,
        float py) noexcept {
        for (size_t i = slide.elements.size(); i > 0; --i) {
            const size_t idx = i - 1;
            const auto& el = slide.elements[idx];
            const float w = (el.size.x > 1.0f) ? el.size.x : 220.0f;
            const float h = (el.size.y > 1.0f) ? el.size.y : 120.0f;
            if (px >= el.position.x && px <= (el.position.x + w) &&
                py >= el.position.y && py <= (el.position.y + h)) {
                return idx;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] static std::optional<size_t> hit_mail_row(int32_t px, int32_t py, size_t max_rows) noexcept {
        if (px < 28 || px > 620 || py < 72) return std::nullopt;
        const size_t idx = static_cast<size_t>((py - 72) / 28);
        if (idx >= max_rows) return std::nullopt;
        return idx;
    }
};

class TriadFramebufferSurface {
public:
    TriadFramebufferSurface(uint32_t width = 1280, uint32_t height = 800)
        : width_(width), height_(height), pixels_(static_cast<size_t>(width) * height, 0xFF121826U) {}

    void resize(uint32_t width, uint32_t height) {
        width_ = width;
        height_ = height;
        pixels_.assign(static_cast<size_t>(width_) * height_, 0xFF121826U);
    }

    void clear(uint32_t argb) noexcept {
        std::fill(pixels_.begin(), pixels_.end(), argb);
    }

    void put_pixel(int32_t x, int32_t y, uint32_t argb) noexcept {
        if (x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_)) return;
        pixels_[static_cast<size_t>(y) * width_ + static_cast<size_t>(x)] = argb;
    }

    void fill_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t argb) noexcept {
        const int32_t x0 = std::max<int32_t>(0, x);
        const int32_t y0 = std::max<int32_t>(0, y);
        const int32_t x1 = std::min<int32_t>(static_cast<int32_t>(width_), x + w);
        const int32_t y1 = std::min<int32_t>(static_cast<int32_t>(height_), y + h);
        for (int32_t row = y0; row < y1; ++row) {
            uint32_t* dst = pixels_.data() + static_cast<size_t>(row) * width_ + static_cast<size_t>(x0);
            std::fill_n(dst, x1 - x0, argb);
        }
    }

    void stroke_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t argb) noexcept {
        if (w <= 0 || h <= 0) return;
        fill_rect(x, y, w, 1, argb);
        fill_rect(x, y + h - 1, w, 1, argb);
        fill_rect(x, y, 1, h, argb);
        fill_rect(x + w - 1, y, 1, h, argb);
    }

    void draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t argb) noexcept {
        int32_t dx = std::abs(x1 - x0);
        int32_t sx = (x0 < x1) ? 1 : -1;
        int32_t dy = -std::abs(y1 - y0);
        int32_t sy = (y0 < y1) ? 1 : -1;
        int32_t err = dx + dy;

        while (true) {
            put_pixel(x0, y0, argb);
            if (x0 == x1 && y0 == y1) break;
            const int32_t e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }

    void draw_text(int32_t x, int32_t y, std::string_view text, uint32_t argb, int32_t scale = 1) noexcept {
        TriadFont8x16::draw_text(x, y, text, argb, [this](int32_t px, int32_t py, uint32_t color) {
            put_pixel(px, py, color);
        }, scale);
    }

    // Draws multi-line text and renders a 2px vertical insertion caret at caret_index
    void draw_text_with_caret(int32_t x,
                              int32_t y,
                              std::string_view text,
                              size_t caret_index,
                              bool caret_visible,
                              uint32_t text_argb,
                              uint32_t caret_argb = 0xFF00E5FFU,
                              int32_t scale = 1) noexcept {
        draw_text(x, y, text, text_argb, scale);
        if (!caret_visible) return;

        const size_t clamped = std::min(caret_index, text.size());
        int32_t cx = x;
        int32_t cy = y;
        const int32_t adv_x = static_cast<int32_t>(TriadFont8x16::kGlyphWidth) * scale;
        const int32_t adv_y = static_cast<int32_t>(TriadFont8x16::kGlyphHeight) * scale + 2;

        for (size_t i = 0; i < clamped; ++i) {
            if (text[i] == '\n') {
                cx = x;
                cy += adv_y;
            } else {
                cx += adv_x;
            }
        }
        fill_rect(cx, cy, 2 * scale, static_cast<int32_t>(TriadFont8x16::kGlyphHeight) * scale, caret_argb);
    }

    void render_sheet_chart(const bos::sheets::SheetChartSpec& spec,
                            const std::vector<bos::sheets::ChartPoint>& pts) noexcept {
        const int32_t x = static_cast<int32_t>(spec.canvas_x);
        const int32_t y = static_cast<int32_t>(spec.canvas_y);
        const int32_t w = static_cast<int32_t>(spec.canvas_w);
        const int32_t h = static_cast<int32_t>(spec.canvas_h);

        fill_rect(x, y, w, h, 0xFF0D1F18U);
        stroke_rect(x, y, w, h, 0xFF34D399U);
        draw_text(x + 12, y + 8, spec.title, 0xFFA7F3D0U, 1);

        if (pts.empty()) return;

        const int32_t plot_x0 = x + 24;
        const int32_t plot_y0 = y + 34;
        const int32_t plot_w = std::max<int32_t>(20, w - 48);
        const int32_t plot_h = std::max<int32_t>(20, h - 58);

        // X/Y axes
        draw_line(plot_x0, plot_y0 + plot_h, plot_x0 + plot_w, plot_y0 + plot_h, 0xFF6EE7B7U);
        draw_line(plot_x0, plot_y0, plot_x0, plot_y0 + plot_h, 0xFF6EE7B7U);

        const int32_t n = static_cast<int32_t>(pts.size());
        const int32_t step_x = std::max<int32_t>(12, plot_w / std::max<int32_t>(1, n));

        int32_t prev_px = 0;
        int32_t prev_py = 0;
        for (int32_t i = 0; i < n; ++i) {
            const int32_t bar_h = static_cast<int32_t>(pts[i].norm_y * static_cast<float>(plot_h - 8));
            const int32_t bx = plot_x0 + 8 + i * step_x;
            const int32_t by = plot_y0 + plot_h - bar_h;

            if (spec.kind == bos::sheets::ChartKind::Bar) {
                const int32_t bw = std::max<int32_t>(8, step_x - 12);
                fill_rect(bx, by, bw, bar_h, 0xFF10B981U);
                stroke_rect(bx, by, bw, bar_h, 0xFFA7F3D0U);
            } else {
                const int32_t cx = bx + step_x / 4;
                fill_rect(cx - 3, by - 3, 6, 6, 0xFF00E5FFU);
                if (i > 0) {
                    draw_line(prev_px, prev_py, cx, by, 0xFF00E5FFU);
                }
                prev_px = cx;
                prev_py = by;
            }
            draw_text(bx, plot_y0 + plot_h + 4, pts[i].label, 0xFFD1FAE5U, 1);
        }
    }

    void render_slide_vectors(const bos::slides::Slide& slide) noexcept {
        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::VectorRect || el.kind == bos::slides::ElementKind::TextBox) {
                const int32_t x = static_cast<int32_t>(el.position.x);
                const int32_t y = static_cast<int32_t>(el.position.y);
                const int32_t w = static_cast<int32_t>(el.size.x);
                const int32_t h = static_cast<int32_t>(el.size.y);
                fill_rect(x, y, w, h, 0xFF303E5CU);
                stroke_rect(x, y, w, h, 0xFF6EB4FFU);
                draw_text(x + 10, y + 10, el.content, 0xFFFFFFFFU, 1);
            } else if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                const auto scene = bos::slides::MermaidLayoutEngine::layout_flowchart(el.content, el.position);
                for (const auto& edge : scene.edges) {
                    const int32_t sx = static_cast<int32_t>(edge.start_pt.x);
                    const int32_t sy = static_cast<int32_t>(edge.start_pt.y);
                    const int32_t ex = static_cast<int32_t>(edge.end_pt.x);
                    const int32_t ey = static_cast<int32_t>(edge.end_pt.y);
                    draw_line(sx, sy, ex, ey, 0xFF00E5FFU);

                    const float dx = edge.end_pt.x - edge.start_pt.x;
                    const float dy = edge.end_pt.y - edge.start_pt.y;
                    const float len = std::hypot(dx, dy);
                    if (len > 1.0f) {
                        const float ux = dx / len;
                        const float uy = dy / len;
                        const float arrow_sz = 9.0f;
                        const int32_t lx = static_cast<int32_t>(edge.end_pt.x - arrow_sz * (ux - 0.45f * uy));
                        const int32_t ly = static_cast<int32_t>(edge.end_pt.y - arrow_sz * (uy + 0.45f * ux));
                        const int32_t rx = static_cast<int32_t>(edge.end_pt.x - arrow_sz * (ux + 0.45f * uy));
                        const int32_t ry = static_cast<int32_t>(edge.end_pt.y - arrow_sz * (uy - 0.45f * ux));
                        draw_line(ex, ey, lx, ly, 0xFF00E5FFU);
                        draw_line(ex, ey, rx, ry, 0xFF00E5FFU);
                    }
                }
                for (const auto& node : scene.nodes) {
                    const int32_t nx = static_cast<int32_t>(node.position.x);
                    const int32_t ny = static_cast<int32_t>(node.position.y);
                    const int32_t nw = static_cast<int32_t>(node.size.x);
                    const int32_t nh = static_cast<int32_t>(node.size.y);
                    fill_rect(nx, ny, nw, nh, 0xFF1A2C44U);
                    stroke_rect(nx, ny, nw, nh, 0xFF00E5FFU);
                    draw_text(nx + 12, ny + 18, node.label, 0xFFE6F7FFU, 1);
                }
            }
        }
    }

    [[nodiscard]] uint32_t width() const noexcept { return width_; }
    [[nodiscard]] uint32_t height() const noexcept { return height_; }
    [[nodiscard]] const uint32_t* data() const noexcept { return pixels_.data(); }

private:
    uint32_t width_{1280};
    uint32_t height_{800};
    std::vector<uint32_t> pixels_;
};


struct alignas(64) TriadShmHeader {
    char magic[8];           // "BOS_SHM1"
    uint32_t width;
    uint32_t height;
    uint32_t stride_bytes;
    uint32_t dirty_flag;
    uint64_t frame_seq;
};

class TriadSharedMemoryChannel {
public:
    ~TriadSharedMemoryChannel() { close(); }

    bool open_or_resize(std::string_view channel_name, uint32_t width, uint32_t height) {
        close();
        if (width == 0 || height == 0) return false;

        name_ = channel_name.starts_with('/') ? std::string(channel_name) : ("/" + std::string(channel_name));
        width_ = width;
        height_ = height;
        mapped_bytes_ = sizeof(TriadShmHeader) + static_cast<size_t>(width_) * height_ * sizeof(uint32_t);

#if defined(_WIN32)
        win_backing_.assign(mapped_bytes_, 0);
        void* ptr = win_backing_.data();
#else
        fd_ = ::shm_open(name_.c_str(), O_CREAT | O_RDWR, 0600);
        if (fd_ < 0) return false;

        if (::ftruncate(fd_, static_cast<off_t>(mapped_bytes_)) != 0) {
            close();
            return false;
        }

        void* ptr = ::mmap(nullptr, mapped_bytes_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if (ptr == MAP_FAILED) {
            close();
            return false;
        }
#endif

        mapped_ptr_ = ptr;
        auto* hdr = header();
        std::memcpy(hdr->magic, "BOS_SHM1", 8);
        hdr->width = width_;
        hdr->height = height_;
        hdr->stride_bytes = width_ * static_cast<uint32_t>(sizeof(uint32_t));
        hdr->dirty_flag = 0;
        hdr->frame_seq = 0;
        return true;
    }

    void publish_frame(const TriadFramebufferSurface& surface) noexcept {
        if (!mapped_ptr_ || surface.width() != width_ || surface.height() != height_) return;
        auto* hdr = header();
        uint32_t* dst_pixels = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(mapped_ptr_) + sizeof(TriadShmHeader));
        std::memcpy(dst_pixels, surface.data(), static_cast<size_t>(width_) * height_ * sizeof(uint32_t));
        hdr->dirty_flag = 1;
        ++hdr->frame_seq;
    }

    void close() noexcept {
#if defined(_WIN32)
        win_backing_.clear();
        mapped_ptr_ = nullptr;
        name_.clear();
#else
        if (mapped_ptr_ != nullptr) {
            ::munmap(mapped_ptr_, mapped_bytes_);
            mapped_ptr_ = nullptr;
        }
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
        if (!name_.empty()) {
            ::shm_unlink(name_.c_str());
            name_.clear();
        }
#endif
        mapped_bytes_ = 0;
    }

    [[nodiscard]] bool is_mapped() const noexcept { return mapped_ptr_ != nullptr; }
    [[nodiscard]] const TriadShmHeader* header() const noexcept {
        return reinterpret_cast<const TriadShmHeader*>(mapped_ptr_);
    }
    [[nodiscard]] TriadShmHeader* header() noexcept {
        return reinterpret_cast<TriadShmHeader*>(mapped_ptr_);
    }
    [[nodiscard]] const uint32_t* pixel_buffer() const noexcept {
        if (!mapped_ptr_) return nullptr;
        return reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(mapped_ptr_) + sizeof(TriadShmHeader));
    }

private:
    std::string name_;
    int fd_{-1};
#if defined(_WIN32)
    std::vector<uint8_t> win_backing_;
#endif
    void* mapped_ptr_{nullptr};
    size_t mapped_bytes_{0};
    uint32_t width_{0};
    uint32_t height_{0};
};

class TriadOSWindowBackend {
public:
    bool create_window(std::string_view title,
                       uint32_t width = 1280,
                       uint32_t height = 800,
                       std::string_view shm_channel = "bos_triad_fb0") {
        (void)title;
        shm_name_ = std::string(shm_channel);
        surface_.resize(width, height);
        (void)shm_.open_or_resize(shm_name_, width, height);
#if defined(BOS_TRIADOS_SYS_HEADERS)
        window_handle_ = triados_compositor_create_surface(title.data(), width, height);
        return window_handle_ != 0;
#else
        window_handle_ = 1;
        return true;
#endif
    }

    bool resize_window(uint32_t width, uint32_t height) {
        if (width == 0 || height == 0) return false;
        surface_.resize(width, height);
        if (!shm_name_.empty()) {
            (void)shm_.open_or_resize(shm_name_, width, height);
        }
#if defined(BOS_TRIADOS_SYS_HEADERS)
        if (window_handle_ != 0) {
            triados_compositor_resize_surface(window_handle_, width, height);
        }
#endif
        return true;
    }

    void push_synthetic_event(TriadWindowEvent ev) {
        injected_events_.push(ev);
    }

    bool poll_event(TriadWindowEvent& out_event) {
        out_event = TriadWindowEvent{};
        if (!injected_events_.empty()) {
            out_event = injected_events_.front();
            injected_events_.pop();
            return true;
        }
#if defined(BOS_TRIADOS_SYS_HEADERS)
        triados_event_t ev{};
        if (!triados_compositor_poll_event(window_handle_, &ev)) return false;
        if (ev.type == TRIADOS_EVENT_QUIT) out_event.kind = TriadEventKind::Quit;
        else if (ev.type == TRIADOS_EVENT_POINTER_DOWN) {
            out_event.kind = TriadEventKind::PointerClick;
            out_event.pointer_x = ev.x;
            out_event.pointer_y = ev.y;
        } else if (ev.type == TRIADOS_EVENT_CHAR) {
            if (ev.ascii == '\b' || ev.ascii == 127) out_event.kind = TriadEventKind::Backspace;
            else if (ev.ascii == '\r' || ev.ascii == '\n') out_event.kind = TriadEventKind::Enter;
            else if (ev.ascii >= 0x20 && ev.ascii <= 0x7E) {
                out_event.kind = TriadEventKind::CharInput;
                out_event.ascii_char = static_cast<char>(ev.ascii);
            }
        } else if (ev.type == TRIADOS_EVENT_KEY_ESC) {
            out_event.kind = TriadEventKind::Quit;
        }
        return true;
#else
        return false;
#endif
    }

    void present_frame() {
        if (shm_.is_mapped()) {
            shm_.publish_frame(surface_);
        }
#if defined(BOS_TRIADOS_SYS_HEADERS)
        if (window_handle_ != 0) {
            triados_compositor_blit_argb8888(window_handle_, surface_.data(), surface_.width(), surface_.height());
        }
#endif
    }

    void destroy_window() {
        shm_.close();
#if defined(BOS_TRIADOS_SYS_HEADERS)
        if (window_handle_ != 0) {
            triados_compositor_destroy_surface(window_handle_);
        }
#endif
        window_handle_ = 0;
    }

    TriadSharedMemoryChannel& shared_memory() noexcept { return shm_; }
    [[nodiscard]] const TriadSharedMemoryChannel& shared_memory() const noexcept { return shm_; }

    TriadFramebufferSurface& surface() noexcept { return surface_; }
    [[nodiscard]] const TriadFramebufferSurface& surface() const noexcept { return surface_; }

private:
    uint64_t window_handle_{0};
    TriadFramebufferSurface surface_;
    std::string shm_name_{"bos_triad_fb0"};
    TriadSharedMemoryChannel shm_;
    std::queue<TriadWindowEvent> injected_events_;
};

} // namespace bos::ui
