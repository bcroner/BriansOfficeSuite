#pragma once
#include "WorkspaceShell.hpp"

struct SDL_Window;
struct SDL_Renderer;

namespace bos::ui {

// The desktop window: Dear ImGui over SDL2. All documents and commands live in
// WorkspaceShell; this class only draws them and turns input into shell calls.
class WorkspaceGui {
public:
    explicit WorkspaceGui(WorkspaceShell& shell) : s_(shell) {}
    ~WorkspaceGui();
    WorkspaceGui(const WorkspaceGui&) = delete;
    WorkspaceGui& operator=(const WorkspaceGui&) = delete;

    // Runs until the window is closed. Returns the process exit code.
    int run();
    // Draws `frames` frames of the given app and writes the last one to a .bmp file
    bool screenshot(ActiveApp app, const std::string& path, int frames = 6);

private:
    bool open_window(bool visible);
    void close_window();
    void draw_frame();
    void present();

    void shortcuts();
    void menu_bar();
    void status_bar();
    void word_view(ActiveApp app_slot);
    void sheets_view();
    void sheet_grid(float height);
    void sheet_chart();
    void database_browser();
    void slides_view();
    void slide_canvas(size_t index, float width, float height, bool interactive);
    void slide_inspector();
    void mail_view();
    void mail_reader(float height);
    void compose_window();
    void account_window();
    void find_bar();
    void palette_popup();
    void search_popup();
    void recovery_popup();
    void quit_popup();
    void app_view(ActiveApp app);

    void save(bool ask_path);
    void open();
    void start_mail_fetch();
    void start_mail_send();
    void poll_mail_jobs();
    void notify(std::string text);
    void tick(uint32_t elapsed_ms);
    [[nodiscard]] uint64_t document_fingerprint() const;

    struct MailJob;

    WorkspaceShell& s_;
    SDL_Window* window_{nullptr};
    SDL_Renderer* renderer_{nullptr};
    bool running_{true};
    bool show_compose_{false};
    bool show_account_{false};
    bool show_database_{false};
    bool show_spelling_{false};
    bool show_chart_{true};
    bool ask_quit_{false};
    bool focus_palette_{false};
    bool focus_find_{false};
    bool focus_formula_{false};
    bool presenting_{false};
    bool scroll_to_selection_{false};
    std::string attach_path_;
    std::string notice_;
    uint32_t notice_ms_{0};
    uint64_t saved_fingerprint_{0};
    std::vector<std::shared_ptr<MailJob>> jobs_;
};

} // namespace bos::ui
