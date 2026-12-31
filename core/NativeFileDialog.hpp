#pragma once
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <commdlg.h>
#endif

#if defined(__TRIADOS__)
  #if __has_include(<triados/vfs_dialog.h>)
    #include <triados/vfs_dialog.h>
    #define BOS_TRIADOS_VFS_DIALOG 1
  #endif
#endif

namespace bos::core {

// The operating system's Open and Save dialogs. A path in `headless_override` is
// returned as it is, without showing anything.
class NativeFileDialog {
public:
    // False where no dialog program is installed; the window then asks for a path itself
    [[nodiscard]] static bool available() {
#if defined(__linux__) && !defined(__TRIADOS__)
        static const bool found = std::system("command -v zenity >/dev/null 2>&1") == 0;
        return found;
#else
        return true;
#endif
    }

    [[nodiscard]] static std::optional<std::filesystem::path> save_bos_dialog(std::string_view default_name = "Document.bos", std::string_view headless_override = "") {
        return save("Save BriansOfficeSuite document", default_name, headless_override);
    }
    [[nodiscard]] static std::optional<std::filesystem::path> open_bos_dialog(std::string_view headless_override = "") {
        return open("Open document", headless_override);
    }
    [[nodiscard]] static std::optional<std::filesystem::path> save_csv_dialog(std::string_view default_name = "Sheet1.csv", std::string_view headless_override = "") {
        return save("Export CSV or TSV", default_name, headless_override);
    }
    [[nodiscard]] static std::optional<std::filesystem::path> open_csv_dialog(std::string_view headless_override = "") {
        return open("Import CSV or TSV", headless_override);
    }

    // Document text (a sheet name, say) ends up in a shell command: keep harmless characters only
    [[nodiscard]] static std::string safe_name(std::string_view name) {
        std::string out;
        for (char c : name) {
            const bool ok = std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '.' || c == '-' || c == '_' || c == ' ';
            out.push_back(ok ? c : '_');
        }
        while (!out.empty() && (out.front() == '-' || out.front() == ' ' || out.front() == '.')) out.erase(0, 1);
        return out.empty() ? "Document" : out;
    }

private:
    static std::optional<std::filesystem::path> save(const char* prompt, std::string_view default_name, std::string_view override_path) {
        if (!override_path.empty()) return std::filesystem::path(override_path);
        const std::string name = safe_name(default_name);
#if defined(__TRIADOS__) && defined(BOS_TRIADOS_VFS_DIALOG)
        char buf[512] = {};
        if (triados_vfs_save_dialog(prompt, name.c_str(), buf, sizeof(buf))) return std::filesystem::path(buf);
        return std::nullopt;
#elif defined(__APPLE__)
        return run(std::string("osascript -e 'POSIX path of (choose file name with prompt \"") + prompt + "\" default name \"" + name + "\")' 2>/dev/null");
#elif defined(__linux__)
        return run(std::string("zenity --file-selection --save --confirm-overwrite --title=\"") + prompt + "\" --filename=\"" + name + "\" 2>/dev/null");
#elif defined(_WIN32)
        return windows_dialog(prompt, name, true);
#else
        (void)prompt;
        return std::nullopt;
#endif
    }

    static std::optional<std::filesystem::path> open(const char* prompt, std::string_view override_path) {
        if (!override_path.empty()) return std::filesystem::path(override_path);
#if defined(__TRIADOS__) && defined(BOS_TRIADOS_VFS_DIALOG)
        char buf[512] = {};
        if (triados_vfs_open_dialog(prompt, "*", buf, sizeof(buf))) return std::filesystem::path(buf);
        return std::nullopt;
#elif defined(__APPLE__)
        return run(std::string("osascript -e 'POSIX path of (choose file with prompt \"") + prompt + "\")' 2>/dev/null");
#elif defined(__linux__)
        return run(std::string("zenity --file-selection --title=\"") + prompt + "\" 2>/dev/null");
#elif defined(_WIN32)
        return windows_dialog(prompt, "", false);
#else
        (void)prompt;
        return std::nullopt;
#endif
    }

#if defined(_WIN32)
    static std::optional<std::filesystem::path> windows_dialog(const char* prompt, const std::string& name, bool saving) {
        std::array<wchar_t, 4096> file{};
        for (size_t i = 0; i < name.size() && i + 1 < file.size(); ++i) file[i] = static_cast<wchar_t>(name[i]);
        const std::wstring title(prompt, prompt + std::string_view(prompt).size());
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFile = file.data();
        ofn.nMaxFile = static_cast<DWORD>(file.size());
        ofn.lpstrTitle = title.c_str();
        ofn.lpstrFilter = L"All files\0*.*\0BriansOfficeSuite (*.bos)\0*.bos\0";
        ofn.Flags = OFN_NOCHANGEDIR | (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        const BOOL ok = saving ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
        return ok ? std::optional(std::filesystem::path(file.data())) : std::nullopt;
    }
#elif !defined(__TRIADOS__)
    static std::optional<std::filesystem::path> run(const std::string& command) {
        FILE* pipe = popen(command.c_str(), "r");
        if (pipe == nullptr) return std::nullopt;
        std::string out;
        std::array<char, 512> buf{};
        while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) out += buf.data();
        const int status = pclose(pipe);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        if (status != 0 || out.empty()) return std::nullopt; // Cancelled
        return std::filesystem::path(out);
    }
#endif
};

} // namespace bos::core
