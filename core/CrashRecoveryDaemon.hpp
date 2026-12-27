#pragma once
#include "DocumentBase.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace bos::core {

class CrashRecoveryDaemon {
public:
    explicit CrashRecoveryDaemon(std::filesystem::path recovery_dir = default_recovery_dir(),
                                 uint32_t interval_ms = 15000)
        : recovery_dir_(std::move(recovery_dir)),
          interval_ms_(std::max<uint32_t>(500, interval_ms)) {}

    [[nodiscard]] static std::filesystem::path default_recovery_dir() {
#if defined(_WIN32)
        const char* home = std::getenv("USERPROFILE");
#else
        const char* home = std::getenv("HOME");
#endif
        const std::filesystem::path base = (home != nullptr && *home != '\0')
            ? std::filesystem::path(home)
            : std::filesystem::current_path();
        return base / ".briansofficesuite" / "recovery";
    }

    void set_recovery_dir(std::filesystem::path dir) {
        recovery_dir_ = std::move(dir);
    }

    [[nodiscard]] const std::filesystem::path& recovery_dir() const noexcept {
        return recovery_dir_;
    }

    void set_interval_ms(uint32_t interval_ms) noexcept {
        interval_ms_ = std::max<uint32_t>(500, interval_ms);
    }

    [[nodiscard]] bool has_unclean_shutdown_snapshot() const {
        std::error_code ec;
        return std::filesystem::exists(recovery_dir_ / "session.lock", ec);
    }

    [[nodiscard]] std::filesystem::path slot_path(std::string_view slot_name) const {
        return recovery_dir_ / (std::string("recovery_") + std::string(slot_name) + ".bos");
    }

    // Atomically writes an IGDC-compressed .bos recovery snapshot + marks session.lock active
    bool write_slot_snapshot(std::string_view slot_name, const DocumentBase& doc) {
        if (recovery_dir_.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(recovery_dir_, ec);

        const auto target = slot_path(slot_name);
        const auto tmp_file = recovery_dir_ / (std::string("recovery_") + std::string(slot_name) + ".bos.tmp");

        if (!doc.save_to_bos(tmp_file)) return false;
        std::filesystem::rename(tmp_file, target, ec);
        if (ec) {
            std::filesystem::remove(target, ec);
            ec.clear();
            std::filesystem::rename(tmp_file, target, ec);
            if (ec) return false;
        }

        std::ofstream lock_out(recovery_dir_ / "session.lock", std::ios::trunc);
        if (lock_out) {
            lock_out << "active\n";
        }
        ++snapshot_count_;
        return true;
    }

    bool restore_slot_snapshot(std::string_view slot_name, DocumentBase& doc) const {
        const auto target = slot_path(slot_name);
        std::error_code ec;
        if (!std::filesystem::exists(target, ec)) return false;
        return doc.load_from_bos(target);
    }

    // Advances auto-save timer; returns true when interval elapses and a snapshot sweep is due
    bool tick(uint32_t dt_ms) noexcept {
        if (!enabled_) return false;
        accum_ms_ += dt_ms;
        if (accum_ms_ >= interval_ms_) {
            accum_ms_ = 0;
            return true;
        }
        return false;
    }

    void mark_clean_shutdown() const {
        std::error_code ec;
        std::filesystem::remove(recovery_dir_ / "session.lock", ec);
    }

    void clear_all_snapshots() const {
        std::error_code ec;
        std::filesystem::remove_all(recovery_dir_, ec);
    }

    [[nodiscard]] uint64_t snapshot_count() const noexcept { return snapshot_count_; }

private:
    std::filesystem::path recovery_dir_;
    uint32_t interval_ms_{15000};
    uint32_t accum_ms_{0};
    uint64_t snapshot_count_{0};
    bool enabled_{true};
};

} // namespace bos::core
