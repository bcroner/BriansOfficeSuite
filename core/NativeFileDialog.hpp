#pragma once
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#if defined(__TRIADOS__)
  #if __has_include(<triados/vfs_dialog.h>)
    #include <triados/vfs_dialog.h>
    #define BOS_TRIADOS_VFS_DIALOG 1
  #endif
#endif

namespace bos::core {

class NativeFileDialog {
public:
    // Opens native OS Save dialog for .bos container files (or returns override path in headless tests)
    [[nodiscard]] static std::optional<std::filesystem::path> save_bos_dialog(
        std::string_view default_name = "Document.bos",
        std::string_view headless_override = "") {
        if (!headless_override.empty()) {
            return std::filesystem::path(headless_override);
        }
#if defined(__TRIADOS__) && defined(BOS_TRIADOS_VFS_DIALOG)
        char out_buf[512] = {};
        if (triados_vfs_save_dialog("Save BriansOfficeSuite Container (.bos)", default_name.data(), out_buf, sizeof(out_buf))) {
            return std::filesystem::path(out_buf);
        }
        return std::nullopt;
#elif defined(__APPLE__)
        std::string cmd = "osascript -e 'POSIX path of (choose file name with prompt \"Save BriansOfficeSuite Container\" default name \"" +
                          std::string(default_name) + "\")' 2>/dev/null";
        return run_pipe_capture(cmd);
#elif defined(__linux__)
        std::string cmd = "zenity --file-selection --save --confirm-overwrite --filename=\"" +
                          std::string(default_name) + "\" 2>/dev/null";
        return run_pipe_capture(cmd);
#else
        return std::filesystem::path(default_name);
#endif
    }

    // Opens native OS Open dialog for .bos container files
    [[nodiscard]] static std::optional<std::filesystem::path> open_bos_dialog(
        std::string_view headless_override = "") {
        if (!headless_override.empty()) {
            return std::filesystem::path(headless_override);
        }
#if defined(__TRIADOS__) && defined(BOS_TRIADOS_VFS_DIALOG)
        char out_buf[512] = {};
        if (triados_vfs_open_dialog("Open BriansOfficeSuite Container (.bos)", "*.bos", out_buf, sizeof(out_buf))) {
            return std::filesystem::path(out_buf);
        }
        return std::nullopt;
#elif defined(__APPLE__)
        return run_pipe_capture("osascript -e 'POSIX path of (choose file with prompt \"Open BriansOfficeSuite Container\")' 2>/dev/null");
#elif defined(__linux__)
        return run_pipe_capture("zenity --file-selection --file-filter=\"*.bos\" 2>/dev/null");
#else
        return std::nullopt;
#endif
    }

    [[nodiscard]] static std::optional<std::filesystem::path> save_csv_dialog(
        std::string_view default_name = "Sheet1.csv",
        std::string_view headless_override = "") {
        if (!headless_override.empty()) return std::filesystem::path(headless_override);
#if defined(__APPLE__)
        std::string cmd = "osascript -e 'POSIX path of (choose file name with prompt \"Export CSV/TSV\" default name \"" +
                          std::string(default_name) + "\")' 2>/dev/null";
        return run_pipe_capture(cmd);
#elif defined(__linux__)
        std::string cmd = "zenity --file-selection --save --confirm-overwrite --filename=\"" +
                          std::string(default_name) + "\" 2>/dev/null";
        return run_pipe_capture(cmd);
#else
        return std::filesystem::path(default_name);
#endif
    }

    [[nodiscard]] static std::optional<std::filesystem::path> open_csv_dialog(
        std::string_view headless_override = "") {
        if (!headless_override.empty()) return std::filesystem::path(headless_override);
#if defined(__APPLE__)
        return run_pipe_capture("osascript -e 'POSIX path of (choose file with prompt \"Import CSV/TSV\")' 2>/dev/null");
#elif defined(__linux__)
        return run_pipe_capture("zenity --file-selection --file-filter=\"*.csv *.tsv\" 2>/dev/null");
#else
        return std::nullopt;
#endif
    }

private:
    [[nodiscard]] static std::optional<std::filesystem::path> run_pipe_capture(const std::string& cmd) {
        FILE* pipe = popen(cmd.c_str(), "r");
        if (!pipe) return std::nullopt;
        std::array<char, 512> buf{};
        std::string result;
        while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
            result += buf.data();
        }
        const int rc = pclose(pipe);
        while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
            result.pop_back();
        }
        if (rc != 0 || result.empty()) return std::nullopt;
        return std::filesystem::path(result);
    }
};

} // namespace bos::core
