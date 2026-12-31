#include "WorkspaceGui.hpp"
#include "MarkdownBlocks.hpp"

#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <atomic>
#include <thread>

namespace bos::ui {

using bos::formats::MarkdownBlocks;
using bos::formats::TextBlock;
using bos::slides::SceneShape;

struct WorkspaceGui::MailJob {
    bool sending{false};
    bos::mail::ServerEndpoint endpoint;
    bos::mail::MailMessage outgoing;
    std::vector<bos::mail::MailMessage> incoming;
    std::string error;
    bool ok{false};
    std::atomic<bool> done{false}; // Set last; the other fields belong to the thread until then
};

namespace {

ImU32 im_color(uint32_t argb, float alpha = 1.0f) {
    return IM_COL32((argb >> 16) & 0xFFU, (argb >> 8) & 0xFFU, argb & 0xFFU, static_cast<int>(static_cast<float>(argb >> 24) * alpha));
}

ImVec4 im_vec(uint32_t argb) { return ImGui::ColorConvertU32ToFloat4(im_color(argb)); }

constexpr uint32_t kAccents[] = {0xFF60A5FAU, 0xFF34D399U, 0xFFC084FCU, 0xFFFBBF24U}; // Word, Sheets, Slides, Mail
constexpr const char* kAppNames[] = {"Word", "Sheets", "Slides", "Mail"};

void apply_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0;
    st.FrameRounding = 5;
    st.PopupRounding = 6;
    st.ChildRounding = 6;
    st.GrabRounding = 4;
    st.FramePadding = {9, 5};
    st.ItemSpacing = {8, 7};
    st.WindowPadding = {12, 10};
    st.ScrollbarSize = 13;
    const auto set = [&](ImGuiCol i, uint32_t c) { st.Colors[i] = im_vec(c); };
    set(ImGuiCol_WindowBg, 0xFF0F172AU);
    set(ImGuiCol_ChildBg, 0xFF111C33U);
    set(ImGuiCol_PopupBg, 0xFF17233DU);
    set(ImGuiCol_MenuBarBg, 0xFF0B1222U);
    set(ImGuiCol_FrameBg, 0xFF1C2A47U);
    set(ImGuiCol_FrameBgHovered, 0xFF25365AU);
    set(ImGuiCol_FrameBgActive, 0xFF2B3F69U);
    set(ImGuiCol_Button, 0xFF223254U);
    set(ImGuiCol_ButtonHovered, 0xFF2F4573U);
    set(ImGuiCol_ButtonActive, 0xFF3B5690U);
    set(ImGuiCol_Border, 0xFF2A3A5CU);
    set(ImGuiCol_Header, 0xFF274066U);
    set(ImGuiCol_HeaderHovered, 0xFF20314FU);
    set(ImGuiCol_HeaderActive, 0xFF30507FU);
    set(ImGuiCol_Text, 0xFFE8EEF9U);
    set(ImGuiCol_TextDisabled, 0xFF93A3C2U);
    set(ImGuiCol_TableHeaderBg, 0xFF1A2743U);
    set(ImGuiCol_TableBorderLight, 0xFF22304FU);
    set(ImGuiCol_TableBorderStrong, 0xFF2A3A5CU);
}

void load_font(float scale) {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar kRanges[] = {0x20, 0x17F, 0x370, 0x3FF, 0x400, 0x52F, 0x2010, 0x2044, 0x20A0, 0x20BF, 0x2122, 0x2122, 0x2190, 0x21FF, 0x2200, 0x22FF, 0};
    for (const char* path : {"/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf", "C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
                             "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"}) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec) && io.Fonts->AddFontFromFileTTF(path, 15.0f * scale, nullptr, kRanges) != nullptr) { io.FontGlobalScale = 1.0f / scale; return; }
    }
    io.Fonts->AddFontDefault();
}

bool tool(const char* label, const char* tip = nullptr, bool active = false) {
    if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool hit = ImGui::Button(label);
    if (active) ImGui::PopStyleColor();
    if (tip != nullptr) ImGui::SetItemTooltip("%s", tip);
    return hit;
}

void next_tool() {
    ImGui::SameLine(0, 5);
}

bool confirm_key() { return ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter); }

float draw_width(ImFont* font, std::string_view t, float size) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, t.data(), t.data() + t.size()).x;
}

} // namespace

// ---------------------------------------------------------------- Window

WorkspaceGui::~WorkspaceGui() { close_window(); }

bool WorkspaceGui::open_window(bool visible) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "Could not open a window: " << SDL_GetError() << "\n";
        return false;
    }
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
    window_ = SDL_CreateWindow("BriansOfficeSuite", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1360, 860,
                               static_cast<Uint32>(SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (visible ? SDL_WINDOW_SHOWN : SDL_WINDOW_HIDDEN)));
    if (window_ != nullptr) renderer_ = SDL_CreateRenderer(window_, -1, visible ? SDL_RENDERER_PRESENTVSYNC : SDL_RENDERER_SOFTWARE);
    if (window_ != nullptr && renderer_ == nullptr) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (renderer_ == nullptr) {
        std::cerr << "Could not open a window: " << SDL_GetError() << "\n";
        return false;
    }
    SDL_SetWindowMinimumSize(window_, 900, 560);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTextCursorBlink = visible;
    apply_style();
    int w = 0, h = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(window_, &w, &h);
    SDL_GetRendererOutputSize(renderer_, &pw, &ph);
    load_font(w > 0 ? static_cast<float>(pw) / static_cast<float>(w) : 1.0f);
    ImGui_ImplSDL2_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer2_Init(renderer_);

    bos::core::SystemClipboard::copy_hook = [](const std::string& t) { return SDL_SetClipboardText(t.c_str()) == 0; };
    bos::core::SystemClipboard::paste_hook = [] {
        char* t = SDL_GetClipboardText();
        std::string out = t != nullptr ? t : "";
        SDL_free(t);
        return out;
    };
    return true;
}

void WorkspaceGui::close_window() {
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
    }
    bos::core::SystemClipboard::copy_hook = nullptr;
    bos::core::SystemClipboard::paste_hook = nullptr;
    if (renderer_ != nullptr) SDL_DestroyRenderer(renderer_);
    if (window_ != nullptr) SDL_DestroyWindow(window_);
    if (window_ != nullptr) SDL_Quit();
    renderer_ = nullptr;
    window_ = nullptr;
}

int WorkspaceGui::run() {
    if (!open_window(true)) return 1;
    saved_fingerprint_ = document_fingerprint();
    uint64_t last = SDL_GetTicks64();
    int settle = 3;
    while (running_) {
        // Wait for input when nothing moves, so an idle window costs no CPU time
        // ImGui hands quick input out over several frames, so keep drawing until it has all arrived
        if (!ImGui::GetCurrentContext()->InputEventsQueue.empty()) settle = 3;
        const bool busy = settle-- > 0 || s_.slide_animator_.is_animating() || s_.rehearsal_mode_active_ || !jobs_.empty();
        SDL_Event e;
        if (!busy) (void)SDL_WaitEventTimeout(nullptr, 250);
        while (SDL_PollEvent(&e) != 0) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            settle = 3;
            if (e.type == SDL_QUIT) ask_quit_ = true;
            if (e.type == SDL_DROPFILE) {
                const std::string path = e.drop.file;
                SDL_free(e.drop.file);
                notify(s_.open_workspace_bos(path) ? "Opened " + path : "Could not open " + path);
            }
            // One key press per frame: otherwise a quickly released Ctrl is gone before its shortcut is seen
            if (e.type == SDL_KEYDOWN) break;
        }
        const uint64_t now = SDL_GetTicks64();
        tick(static_cast<uint32_t>(now - last));
        last = now;
        draw_frame();
        present();
    }
    s_.finish_clean_session();
    close_window();
    return 0;
}

bool WorkspaceGui::screenshot(ActiveApp app, const std::string& path, int frames) {
    if (window_ == nullptr && !open_window(false)) return false;
    s_.switch_workspace(app);
    SDL_Event e;
    for (int i = 0; i < frames; ++i) {
        while (SDL_PollEvent(&e) != 0) ImGui_ImplSDL2_ProcessEvent(&e);
        draw_frame();
        if (i + 1 < frames) present();
    }
    ImGui::Render();
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(renderer_, &w, &h);
    SDL_Surface* shot = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    const bool ok = shot != nullptr && SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888, shot->pixels, shot->pitch) == 0 && SDL_SaveBMP(shot, path.c_str()) == 0;
    SDL_FreeSurface(shot);
    return ok;
}

void WorkspaceGui::present() {
    ImGui::Render();
    const ImGuiIO& io = ImGui::GetIO();
    SDL_RenderSetScale(renderer_, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(renderer_, 15, 23, 42, 255);
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
    SDL_RenderPresent(renderer_);
}

void WorkspaceGui::tick(uint32_t ms) {
    poll_mail_jobs();
    (void)s_.tick_autosave_daemon(ms);
    (void)s_.tick_rehearsal(ms);
    notice_ms_ = notice_ms_ > ms ? notice_ms_ - ms : 0;
}

void WorkspaceGui::notify(std::string text) {
    notice_ = std::move(text);
    notice_ms_ = 6000;
}

// Changes whenever any document changes
uint64_t WorkspaceGui::document_fingerprint() const {
    uint64_t h = 14695981039346656037ULL;
    const auto add = [&](const std::vector<uint8_t>& bytes) { for (uint8_t b : bytes) { h ^= b; h *= 1099511628211ULL; } };
    if (s_.models_.word_doc) add(s_.models_.word_doc->serialize_raw());
    for (const auto& tab : s_.workbook_.sheets()) {
        tab.store.for_each_cell([&](uint32_t c, size_t r, const bos::sheets::CellValue& v) {
            bos::core::ByteWriter w;
            w.u32(c);
            w.u64(r);
            const auto f = s_.workbook_formulas_.find(s_.make_sheet_cell_key(static_cast<size_t>(&tab - s_.workbook_.sheets().data()), c, r));
            w.str(f != s_.workbook_formulas_.end() ? f->second : s_.inspect_value_text(v)); // Not RAND()'s latest value
            add(w.take());
        });
    }
    if (s_.models_.slide_deck) { s_.store_slide_properties(); add(s_.models_.slide_deck->serialize_raw()); }
    if (s_.models_.mail_store) for (const auto& m : s_.models_.mail_store->messages()) { bos::core::ByteWriter w; w.str(m.message_id); w.str(m.subject); add(w.take()); }
    return h;
}

// ---------------------------------------------------------------- Frame

void WorkspaceGui::draw_frame() {
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    shortcuts();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

    if (presenting_ && s_.models_.slide_deck && !s_.models_.slide_deck->slides().empty()) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##present", nullptr, fixed);
        const float notes_h = s_.presenter_view_open_ ? 130.0f : 0.0f;
        slide_canvas(s_.active_slide_idx_, vp->WorkSize.x, vp->WorkSize.y - notes_h, false);
        if (s_.presenter_view_open_) {
            ImGui::SetCursorPos({16, vp->WorkSize.y - notes_h + 8});
            ImGui::Text("%s    Slide %zu of %zu", s_.formatted_presenter_clock().c_str(), s_.active_slide_idx_ + 1, s_.models_.slide_deck->slides().size());
            ImGui::SetCursorPosX(16);
            ImGui::PushTextWrapPos(vp->WorkSize.x - 16);
            ImGui::TextUnformatted(s_.active_slide_notes().c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return;
    }
    presenting_ = false;

    ImGui::Begin("##workspace", nullptr, fixed | ImGuiWindowFlags_MenuBar);
    menu_bar();
    if (s_.find_replace_open_) find_bar();
    const float status_h = ImGui::GetFrameHeight() + 4;
    ImGui::BeginChild("##body", {0, -status_h}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    if (s_.split_pane_enabled_) {
        const float half = (ImGui::GetContentRegionAvail().x - 10) / 2;
        const ActiveApp left = s_.active_app_;
        for (int pane = 0; pane < 2; ++pane) {
            const bool focused = s_.right_pane_focused_ == (pane == 1);
            if (pane == 1) ImGui::SameLine(0, 10);
            ImGui::PushStyleColor(ImGuiCol_Border, im_vec(focused ? 0xFF34D399U : 0xFF2A3A5CU));
            ImGui::BeginChild(pane == 0 ? "##left" : "##right", {half, 0}, ImGuiChildFlags_Borders);
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) s_.right_pane_focused_ = pane == 1;
            app_view(pane == 0 ? left : s_.secondary_app_);
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    } else {
        app_view(s_.active_app_);
    }
    ImGui::EndChild();
    status_bar();
    ImGui::End();

    if (show_compose_ || s_.compose_mode_) compose_window();
    if (show_account_) account_window();
    palette_popup();
    search_popup();
    recovery_popup();
    quit_popup();
}

void WorkspaceGui::app_view(ActiveApp app) {
    switch (app) {
        case ActiveApp::Word: word_view(app); break;
        case ActiveApp::Sheets: sheets_view(); break;
        case ActiveApp::Slides: slides_view(); break;
        case ActiveApp::Mail: mail_view(); break;
    }
}

void WorkspaceGui::shortcuts() {
    const ImGuiIO& io = ImGui::GetIO();
    const auto chord = [](ImGuiKeyChord k) { return ImGui::IsKeyChordPressed(k); };
    const ActiveApp app = s_.split_pane_enabled_ ? s_.focused_split_app() : s_.active_app_;
    const bool typing = io.WantTextInput;

    if (presenting_) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) presenting_ = false;
        const size_t n = s_.models_.slide_deck->slides().size();
        if ((ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_PageDown) || ImGui::IsKeyPressed(ImGuiKey_Space) || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) && s_.active_slide_idx_ + 1 < n) s_.select_slide_with_transition(s_.active_slide_idx_ + 1);
        if ((ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_PageUp)) && s_.active_slide_idx_ > 0) s_.select_slide_with_transition(s_.active_slide_idx_ - 1);
        return;
    }
    if (chord(ImGuiMod_Ctrl | ImGuiKey_K)) { if (s_.command_palette_open_) s_.close_command_palette(); else { s_.open_command_palette(); focus_palette_ = true; } }
    if (chord(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F)) { s_.open_global_search(); focus_palette_ = true; }
    else if (chord(ImGuiMod_Ctrl | ImGuiKey_F)) { s_.open_find_replace(false); focus_find_ = true; }
    if (chord(ImGuiMod_Ctrl | ImGuiKey_H)) { s_.open_find_replace(true); focus_find_ = true; }
    if (chord(ImGuiMod_Ctrl | ImGuiKey_S)) save(false);
    if (chord(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S)) save(true);
    if (chord(ImGuiMod_Ctrl | ImGuiKey_O)) open();
    if (chord(ImGuiMod_Ctrl | ImGuiKey_Q)) ask_quit_ = true;
    for (int i = 0; i < 4; ++i) if (chord(ImGuiMod_Ctrl | static_cast<ImGuiKey>(ImGuiKey_1 + i))) { s_.disable_split_pane(); s_.switch_workspace(static_cast<ActiveApp>(i)); }

    // The Word editor leaves undo to the document history; other text fields keep their own
    const bool field_undo = typing && app != ActiveApp::Word;
    const auto step = [&](bool back) {
        if (app == ActiveApp::Word) (void)(back ? s_.word_undo() : s_.word_redo());
        if (app == ActiveApp::Sheets) (void)(back ? s_.sheet_undo() : s_.sheet_redo());
        if (app == ActiveApp::Slides) (void)(back ? s_.slide_undo() : s_.slide_redo());
    };
    if (!field_undo) {
        if (chord(ImGuiMod_Ctrl | ImGuiKey_Z)) step(true);
        if (chord(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || chord(ImGuiMod_Ctrl | ImGuiKey_Y)) step(false);
    }
    if (typing || s_.command_palette_open_ || s_.global_search_open_) return;

    if (s_.split_pane_enabled_ && ImGui::IsKeyPressed(ImGuiKey_Tab, false)) { s_.toggle_split_pane_focus(); return; }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) s_.close_find_replace();
    if (app == ActiveApp::Slides) {
        if (ImGui::IsKeyPressed(ImGuiKey_F5)) { presenting_ = true; s_.start_presenter_timer(); }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) (void)s_.delete_selected_element();
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) s_.select_slide_with_transition(s_.active_slide_idx_ + 1);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp) && s_.active_slide_idx_ > 0) s_.select_slide_with_transition(s_.active_slide_idx_ - 1);
    }
    if (app != ActiveApp::Sheets || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;

    if (chord(ImGuiMod_Ctrl | ImGuiKey_C)) (void)s_.copy_active_selection_to_clipboard();
    if (chord(ImGuiMod_Ctrl | ImGuiKey_X)) { (void)s_.copy_active_selection_to_clipboard(); s_.clear_selection(); }
    if (chord(ImGuiMod_Ctrl | ImGuiKey_V)) (void)s_.paste_text_into_sheet(bos::core::SystemClipboard::paste_text());
    if (chord(ImGuiMod_Ctrl | ImGuiKey_D)) (void)s_.fill_selection(true);
    if (chord(ImGuiMod_Ctrl | ImGuiKey_R)) (void)s_.fill_selection(false);
    if (chord(ImGuiMod_Ctrl | ImGuiKey_A)) { const auto [c, r] = s_.models_.sheet_store->used_extent(); s_.select_sheet_range(0, 0, std::max(c, 1U) - 1, std::max<size_t>(r, 1) - 1); }
    if (chord(ImGuiMod_Alt | ImGuiKey_Equal)) (void)s_.trigger_auto_sum();
    const auto move = [&](int dc, int dr) {
        if (io.KeyShift) {
            const auto next = [](int64_t v, int d, int64_t limit) { return std::clamp<int64_t>(v + d, 0, limit - 1); };
            s_.select_sheet_range(s_.selection_anchor_col_, s_.selection_anchor_row_, static_cast<uint32_t>(next(s_.selected_col_, dc, bos::sheets::kMaxSheetCols)),
                                  static_cast<size_t>(next(static_cast<int64_t>(s_.selected_row_), dr, static_cast<int64_t>(bos::sheets::kMaxSheetRows))));
        } else s_.move_sheet_selection(dc, dr);
        scroll_to_selection_ = true;
    };
    if (!io.KeyCtrl && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) move(-1, 0);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_Tab)) move(1, 0);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) move(0, -1);
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || confirm_key()) move(0, 1);
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) move(0, 10);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) move(0, -10);
        if (ImGui::IsKeyPressed(ImGuiKey_F2)) focus_formula_ = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) s_.clear_selection();
        if (io.InputQueueCharacters.Size > 0) { // Typing starts a new entry in the selected cell
            std::string typed;
            for (ImWchar ch : io.InputQueueCharacters) {
                char utf8[5] = {};
                ImTextCharToUtf8(utf8, ch);
                if (ch >= 32) typed += utf8;
            }
            if (!typed.empty()) { s_.copy_to_buf(s_.formula_bar_buf_, typed); focus_formula_ = true; }
        }
    }
}

void WorkspaceGui::menu_bar() {
    if (!ImGui::BeginMenuBar()) return;
    for (int i = 0; i < 4; ++i) {
        const bool on = static_cast<int>(s_.active_app_) == i && !s_.split_pane_enabled_;
        ImGui::PushStyleColor(ImGuiCol_Text, on ? IM_COL32(11, 18, 34, 255) : im_color(kAccents[i]));
        ImGui::PushStyleColor(ImGuiCol_Button, on ? im_color(kAccents[i]) : IM_COL32(0, 0, 0, 0));
        if (ImGui::Button(kAppNames[i])) { s_.disable_split_pane(); s_.switch_workspace(static_cast<ActiveApp>(i)); }
        ImGui::PopStyleColor(2);
    }
    ImGui::Separator();
    const auto command = [&](const char* label, const char* id, const char* keys = nullptr) {
        if (!ImGui::MenuItem(label, keys)) return;
        const auto before = s_.last_export_path_;
        s_.last_export_path_.clear();
        const bool ok = s_.execute_palette_command(id);
        if (!s_.last_export_path_.empty()) notify((ok ? "Saved " : "Could not write ") + s_.last_export_path_.string());
        else s_.last_export_path_ = before;
    };
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open...", "Ctrl+O")) open();
        if (ImGui::MenuItem("Save", "Ctrl+S")) save(false);
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) save(true);
        ImGui::Separator();
        if (ImGui::BeginMenu("Export document")) {
            command("PDF", "word.export_pdf");
            command("Word (.docx)", "word.export_docx");
            for (const auto& c : s_.all_palette_commands()) {
                if (c.id.starts_with("word.export_") && c.id != "word.export_pdf" && c.id != "word.export_docx") command(c.title.substr(c.title.find("Export ") + 7).c_str(), c.id.c_str());
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Export workbook")) {
            command("Excel (.xlsx)", "sheets.export_xlsx");
            if (ImGui::MenuItem("Active tab as CSV")) { const auto p = s_.export_target("brianssheets_export.csv"); notify(s_.export_active_sheet_csv(p.string()) ? "Saved " + p.string() : "Could not write " + p.string()); }
            if (ImGui::MenuItem("Active tab as BriansDB table (.bdb)")) { const auto p = s_.export_target(bos::core::NativeFileDialog::safe_name(s_.workbook_.active_sheet().name) + ".bdb"); notify(s_.export_active_sheet_bdb(p) ? "Saved " + p.string() : "The tab is empty or the file cannot be written"); }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Export slides")) {
            command("PDF", "slides.export_pdf");
            command("HTML slideshow", "slides.export_html");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Export message")) {
            command("Email file (.eml)", "mail.export_eml");
            command("Markdown", "mail.export_md");
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Ctrl+Q")) ask_quit_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        command("Undo", "edit.undo", "Ctrl+Z");
        command("Redo", "edit.redo", "Ctrl+Shift+Z");
        ImGui::Separator();
        if (ImGui::MenuItem("Find & Replace", "Ctrl+F")) { s_.open_find_replace(false); focus_find_ = true; }
        if (ImGui::MenuItem("Search Everything", "Ctrl+Shift+F")) { s_.open_global_search(); focus_palette_ = true; }
        if (ImGui::MenuItem("Command Palette", "Ctrl+K")) { s_.open_command_palette(); focus_palette_ = true; }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Word + Sheets side by side")) s_.enable_split_pane(ActiveApp::Word, ActiveApp::Sheets);
        if (ImGui::MenuItem("Sheets + Slides side by side")) s_.enable_split_pane(ActiveApp::Sheets, ActiveApp::Slides);
        if (ImGui::MenuItem("Single app", nullptr, false, s_.split_pane_enabled_)) s_.disable_split_pane();
        ImGui::EndMenu();
    }
    const std::string& path = s_.active_document_path();
    const std::string name = path.empty() ? "not saved yet" : std::filesystem::path(path).filename().string();
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(name.c_str()).x - 20);
    ImGui::TextDisabled("%s", name.c_str());
    ImGui::EndMenuBar();
}

void WorkspaceGui::status_bar() {
    if (notice_ms_ > 0) ImGui::TextColored(im_vec(0xFF7DD3FCU), "%s", notice_.c_str());
    else if (s_.active_app_ == ActiveApp::Word) {
        const auto w = s_.word_document_stats();
        ImGui::TextDisabled("%zu words   %zu paragraphs   %zu sentences   about %zu min to read   %zu page(s)", w.word_count, w.paragraph_count, w.sentence_count, w.reading_time_minutes, s_.word_page_count());
    } else if (s_.active_app_ == ActiveApp::Sheets) {
        const auto [c0, r0, c1, r1] = s_.selection_bounds();
        double sum = 0;
        size_t count = 0;
        if ((r1 - r0 + 1) * (c1 - c0 + 1) <= 200000) {
            for (size_t r = r0; r <= r1; ++r) for (uint32_t c = c0; c <= c1; ++c) {
                const auto v = s_.models_.sheet_store->get_cell(c, r);
                if (std::holds_alternative<double>(v)) { sum += std::get<double>(v); ++count; }
            }
        }
        if (count > 1) ImGui::TextDisabled("%s   Sum %.10g   Average %.10g   Count %zu", s_.selected_range_label().c_str(), sum, sum / static_cast<double>(count), count);
        else ImGui::TextDisabled("%s", s_.selected_range_label().c_str());
    } else if (s_.active_app_ == ActiveApp::Slides && s_.models_.slide_deck) {
        ImGui::TextDisabled("Slide %zu of %zu   F5 presents", s_.models_.slide_deck->slides().empty() ? 0 : s_.active_slide_idx_ + 1, s_.models_.slide_deck->slides().size());
    } else if (s_.active_app_ == ActiveApp::Mail) {
        ImGui::TextDisabled("%s%s", jobs_.empty() ? "" : "Working...   ", s_.mail_status_message().c_str());
    }
}

void WorkspaceGui::save(bool ask_path) {
    std::string path = ask_path ? std::string() : s_.active_document_path();
    if (path.empty() && !bos::core::NativeFileDialog::available()) {
        static constexpr const char* kNames[] = {"Document.bos", "Workbook.bos", "Slides.bos", "Mail.bos"};
        const auto target = s_.export_target(kNames[static_cast<size_t>(s_.active_app_)]); // No dialog program: save next to the exports
        path = target.string();
    }
    if (s_.save_workspace_bos(path)) {
        notify("Saved " + (s_.active_document_path().empty() ? "the document" : s_.active_document_path()));
        saved_fingerprint_ = document_fingerprint();
    } else if (!path.empty()) {
        notify("Could not save " + path);
    }
}

void WorkspaceGui::open() {
    if (!bos::core::NativeFileDialog::available()) { notify("Install zenity for file dialogs, or drop a file onto this window"); return; }
    const auto path = bos::core::NativeFileDialog::open_bos_dialog();
    if (!path) return;
    notify(s_.open_workspace_bos(path->string()) ? "Opened " + path->string() : "Could not open " + path->string());
}

// ---------------------------------------------------------------- Word

namespace {

struct EditorState {
    std::string shown; // What the text field held after its last frame
    size_t* caret{nullptr};
};

int editor_callback(ImGuiInputTextCallbackData* d) {
    *static_cast<size_t*>(d->UserData) = static_cast<size_t>(d->CursorPos);
    return 0;
}

// Text with **bold**, *italic* and `code`, wrapped at the right edge
void rich_text(std::string_view text, float size, ImU32 color, bool all_bold = false) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = std::max(80.0f, ImGui::GetContentRegionAvail().x);
    float x = 0, y = 0;
    const float line_h = size * 1.4f;
    for (const auto& run : MarkdownBlocks::runs(text)) {
        const bool bold = run.bold || all_bold;
        const ImU32 c = run.code ? im_color(0xFFFCA5A5U) : run.italic ? im_color(0xFFA5C8FFU) : color;
        size_t pos = 0;
        while (pos < run.text.size()) {
            size_t end = run.text.find(' ', pos);
            end = end == std::string::npos ? run.text.size() : end + 1;
            const std::string_view word(run.text.data() + pos, end - pos);
            const float w = draw_width(font, word, size);
            if (x > 0 && x + w > width) { x = 0; y += line_h; }
            const ImVec2 at(origin.x + x, origin.y + y);
            dl->AddText(font, size, at, c, word.data(), word.data() + word.size());
            if (bold) dl->AddText(font, size, {at.x + 0.6f, at.y}, c, word.data(), word.data() + word.size());
            x += w;
            pos = end;
        }
    }
    ImGui::Dummy({width, y + line_h});
}

void draw_markdown(std::string_view doc) {
    const ImU32 ink = im_color(0xFFE8EEF9U);
    const float base = ImGui::GetFontSize();
    int table = 0;
    for (const auto& b : MarkdownBlocks::parse(doc)) {
        switch (b.kind) {
            case TextBlock::Kind::Heading: {
                static constexpr float kScale[] = {1.8f, 1.5f, 1.25f, 1.1f, 1.0f, 1.0f};
                ImGui::Dummy({0, base * 0.3f});
                rich_text(b.text, base * kScale[std::clamp(b.level, 1, 6) - 1], im_color(0xFFFFFFFFU), true);
                break;
            }
            case TextBlock::Kind::Bullet:
            case TextBlock::Kind::Ordered: {
                const float indent = base * (1.2f + 1.4f * static_cast<float>(b.level));
                ImGui::Indent(indent);
                const std::string mark = b.kind == TextBlock::Kind::Bullet ? "\xE2\x80\xA2" : std::to_string(b.number) + ".";
                ImGui::TextUnformatted(mark.c_str());
                ImGui::SameLine(0, 8);
                rich_text(b.text, base, ink);
                ImGui::Unindent(indent);
                break;
            }
            case TextBlock::Kind::Quote:
                ImGui::Indent(base * 1.5f);
                rich_text(b.text, base, im_color(0xFF93A3C2U));
                ImGui::Unindent(base * 1.5f);
                break;
            case TextBlock::Kind::Code: ImGui::TextColored(im_vec(0xFFA7F3D0U), "  %s", b.text.c_str()); break;
            case TextBlock::Kind::PageBreak: ImGui::SeparatorText("page break"); break;
            case TextBlock::Kind::Table:
                ImGui::PushID(table++);
                if (ImGui::BeginTable("##t", std::clamp(static_cast<int>(b.table.headers.size()), 1, 64), ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    const auto row = [&](const std::vector<std::string>& cells, bool head) {
                        ImGui::TableNextRow();
                        for (size_t c = 0; c < std::min<size_t>(b.table.headers.size(), 64); ++c) {
                            ImGui::TableSetColumnIndex(static_cast<int>(c));
                            rich_text(c < cells.size() ? cells[c] : "", base, ink, head);
                        }
                    };
                    row(b.table.headers, true);
                    for (const auto& r : b.table.rows) row(r, false);
                    ImGui::EndTable();
                }
                ImGui::PopID();
                break;
            case TextBlock::Kind::Paragraph:
                if (b.text.empty()) ImGui::Dummy({0, base * 0.5f});
                else rich_text(b.text, base, ink);
                break;
        }
    }
}

} // namespace

void WorkspaceGui::word_view(ActiveApp) {
    if (!s_.models_.word_doc) return;
    if (tool("Undo")) (void)s_.word_undo();
    next_tool();
    if (tool("Redo")) (void)s_.word_redo();
    next_tool();
    if (tool("Table", "Insert a 3 x 3 table at the cursor")) (void)s_.insert_word_table(2, 3);
    next_tool();
    if (tool("Contents", "Insert a table of contents at the top")) (void)s_.insert_word_table_of_contents();
    next_tool();
    if (tool("Page break")) (void)s_.insert_word_page_break();
    next_tool();
    if (tool("Pages", "Show the text page by page", s_.word_print_preview_)) s_.set_word_print_preview(!s_.word_print_preview_);
    next_tool();
    const auto misspelled = s_.check_word_spelling();
    if (tool(("Spelling (" + std::to_string(misspelled.size()) + ")###spelling").c_str(), "Words that are not in the dictionary", show_spelling_)) show_spelling_ = !show_spelling_;
    const auto equations = s_.models_.word_doc->buffer().extract_latex_blocks().size();
    if (equations > 0) { next_tool(); ImGui::TextDisabled("%zu LaTeX equation(s)", equations); }

    if (show_spelling_ && !misspelled.empty()) {
        ImGui::BeginChild("##spelling", {0, 110}, ImGuiChildFlags_Borders);
        const auto span = misspelled.front(); // One at a time; suggestions are slow to compute for many
        static std::string word;
        static std::vector<std::string> suggestions;
        if (word != span.word) { word = span.word; suggestions = s_.spell_checker_.suggest(word, 6); }
        ImGui::Text("\"%s\"", span.word.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Add to dictionary")) s_.add_word_to_custom_dictionary(span.word);
        else for (const auto& sug : suggestions) {
            ImGui::SameLine();
            if (ImGui::SmallButton(sug.c_str())) { (void)s_.apply_spelling_correction(span, sug); break; }
        }
        std::string rest;
        for (size_t i = 1; i < std::min<size_t>(misspelled.size(), 40); ++i) rest += misspelled[i].word + "   ";
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("%s", rest.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
    }

    const ImVec2 area = ImGui::GetContentRegionAvail();
    const float half = area.x > 720 ? (area.x - 10) / 2 : area.x;
    static std::string shown;
    const ImGuiID id = ImGui::GetID("##editor");
    if (shown != s_.word_editor_text_) { // Changed from outside (undo, a command, ...): the field must drop its own copy
        if (auto* st = ImGui::GetInputTextState(id)) st->ReloadUserBufAndKeepSelection();
    }
    if (ImGui::InputTextMultiline("##editor", &s_.word_editor_text_, {half, area.y}, ImGuiInputTextFlags_NoUndoRedo | ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackAlways, editor_callback, &s_.word_caret_pos_)) {
        s_.commit_word_editor_text(std::string(s_.word_editor_text_));
    }
    shown = s_.word_editor_text_;
    if (half == area.x) return;

    ImGui::SameLine(0, 10);
    ImGui::BeginChild("##preview", {0, area.y}, ImGuiChildFlags_Borders);
    if (s_.word_print_preview_) {
        const auto pages = s_.paginate_word_pages();
        s_.set_current_word_page(s_.word_current_page_);
        if (ImGui::SmallButton("<") && s_.word_current_page_ > 0) s_.set_current_word_page(s_.word_current_page_ - 1);
        ImGui::SameLine();
        ImGui::Text("Page %zu of %zu", s_.word_current_page_ + 1, pages.size());
        ImGui::SameLine();
        if (ImGui::SmallButton(">")) s_.set_current_word_page(s_.word_current_page_ + 1);
        ImGui::SameLine(0, 20);
        using M = bos::word::PageMarginPreset;
        for (const auto& [label, preset] : {std::pair{"Narrow", M::Narrow}, std::pair{"Normal", M::Normal}, std::pair{"Wide", M::Wide}}) {
            if (ImGui::RadioButton(label, s_.word_page_margin() == preset)) s_.set_word_page_margin(preset);
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();
        if (s_.word_current_page_ < pages.size()) for (const auto& l : pages[s_.word_current_page_]) ImGui::TextUnformatted(l.c_str());
    } else {
        draw_markdown(s_.word_editor_text_);
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------- Sheets

void WorkspaceGui::sheets_view() {
    using Style = bos::sheets::NumberStyleKind;
    const size_t sheet = s_.workbook_.active_index();
    if (tool("Undo")) (void)s_.sheet_undo();
    next_tool();
    if (tool("Redo")) (void)s_.sheet_redo();
    next_tool();
    if (tool("Sum", "Add up the numbers above, to the left, or in the selection (Alt+=)")) (void)s_.trigger_auto_sum();
    next_tool();
    if (tool("A-Z", "Sort the rows below the header by this column")) (void)s_.sort_active_column(true);
    next_tool();
    if (tool("Z-A", "Sort in descending order")) (void)s_.sort_active_column(false);
    next_tool();
    if (tool("$", "Currency")) s_.set_selection_number_format({Style::Currency, 2, '$'});
    next_tool();
    if (tool("%", "Percent")) s_.set_selection_number_format({Style::Percentage, 1, '$'});
    next_tool();
    if (tool("1e3", "Scientific")) s_.set_selection_number_format({Style::Scientific, 2, '$'});
    next_tool();
    if (tool(".0+", "More decimals")) s_.adjust_selection_decimal_places(1);
    next_tool();
    if (tool(".0-", "Fewer decimals")) s_.adjust_selection_decimal_places(-1);
    next_tool();
    if (tool("Plain", "Remove the number format")) s_.set_selection_number_format({});
    next_tool();
    if (tool("Highlight...")) ImGui::OpenPopup("highlight");
    next_tool();
    if (tool("Freeze", "Keep rows above and columns left of the selection in view", s_.frozen_rows_ + s_.frozen_cols_ > 0)) {
        if (s_.frozen_rows_ + s_.frozen_cols_ > 0) s_.unfreeze_panes();
        else if (s_.selected_row_ + s_.selected_col_ > 0) s_.freeze_panes_at_selection();
        else s_.set_frozen_panes(1, 0);
    }
    next_tool();
    if (tool("Pivot...")) ImGui::OpenPopup("pivot");
    next_tool();
    if (tool("Chart", "Chart of the selected labels and values")) {
        const auto [c0, r0, c1, r1] = s_.selection_bounds();
        if (c1 > c0 && r1 >= r0) {
            const bool header = !std::holds_alternative<double>(s_.models_.sheet_store->get_cell(c1, r0)) && r1 > r0;
            const auto head = s_.models_.sheet_store->get_cell(c1, r0);
            s_.bind_live_chart(header ? s_.inspect_value_text(head) : "Chart", s_.live_chart_.kind, c0, c1, header ? r0 + 1 : r0, r1);
            show_chart_ = true;
        } else notify("Select a column of labels and a column of numbers first");
    }
    next_tool();
    if (tool("BriansDB", "Query .bdb files", show_database_)) show_database_ = !show_database_;

    const auto [c0, r0, c1, r1] = s_.selection_bounds();
    if (ImGui::BeginPopup("highlight")) {
        static double limit = 50;
        ImGui::SetNextItemWidth(120);
        ImGui::InputDouble("limit", &limit);
        const auto add = [&](bos::sheets::CondRuleKind kind, uint32_t color, uint32_t low) { s_.add_conditional_format_rule({kind, c0, r0, c1, r1, limit, color, low}); ImGui::CloseCurrentPopup(); };
        if (ImGui::Button("Greater than")) add(bos::sheets::CondRuleKind::GreaterThan, 0xFF166534U, 0xFF7F1D1DU);
        ImGui::SameLine();
        if (ImGui::Button("Less than")) add(bos::sheets::CondRuleKind::LessThan, 0xFF7F1D1DU, 0xFF7F1D1DU);
        ImGui::SameLine();
        if (ImGui::Button("Colour scale")) add(bos::sheets::CondRuleKind::ColorScale, 0xFF166534U, 0xFF7F1D1DU);
        if (ImGui::Button("Remove all highlights")) { s_.clear_conditional_format_rules(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("pivot")) {
        static int op = 0;
        ImGui::TextUnformatted("Group the first selected column, combine the last one.");
        ImGui::Combo("Combine by", &op, "Sum\0Average\0Count\0");
        if (ImGui::Button("Create to the right of the selection")) {
            bos::sheets::PivotSpec p;
            p.src_min_col = c0; p.src_max_col = c1; p.src_min_row = r0; p.src_max_row = r1;
            p.group_col = c0; p.value_col = c1; p.op = static_cast<bos::sheets::PivotAggOp>(op);
            p.dest_col = c1 + 2; p.dest_row = r0;
            notify(std::to_string(s_.generate_pivot_table(p)) + " group(s)");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Formula bar
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(im_vec(kAccents[1]), "%s", s_.selected_cell_label().c_str());
    ImGui::SameLine(70);
    static bool caret_to_end = false;
    static std::string edited_cell;
    if (focus_formula_) { ImGui::SetKeyboardFocusHere(); focus_formula_ = false; caret_to_end = true; }
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 270);
    const auto to_end = [](ImGuiInputTextCallbackData* d) {
        auto* flag = static_cast<bool*>(d->UserData);
        if (*flag) { d->ClearSelection(); d->CursorPos = d->BufTextLen; *flag = false; }
        return 0;
    };
    const bool entered = ImGui::InputTextWithHint("##formula", "Number, text or =formula", s_.formula_bar_buf_.data(), s_.formula_bar_buf_.size(), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackAlways, to_end, &caret_to_end);
    if (ImGui::IsItemActivated()) edited_cell = s_.make_sheet_cell_key(sheet, s_.selected_col_, s_.selected_row_);
    const bool tabbed = ImGui::IsItemDeactivatedAfterEdit() && ImGui::IsKeyDown(ImGuiKey_Tab);
    if (entered || tabbed) {
        if (!s_.commit_formula_bar(std::string(s_.formula_bar_buf_.data()))) notify("That entry is not valid here");
        s_.move_sheet_selection(tabbed ? 1 : 0, tabbed ? 0 : 1);
        scroll_to_selection_ = true;
    } else if (ImGui::IsItemDeactivated() && edited_cell == s_.make_sheet_cell_key(sheet, s_.selected_col_, s_.selected_row_)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) s_.sync_formula_bar_from_selection();
        else if (std::string(s_.formula_bar_buf_.data()) != s_.cell_edit_text(sheet, s_.selected_col_, s_.selected_row_)) (void)s_.commit_formula_bar(std::string(s_.formula_bar_buf_.data()));
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##filter", "Filter this column...", s_.sheet_filter_buf_.data(), s_.sheet_filter_buf_.size())) s_.set_sheet_auto_filter(s_.active_sheet_filters_.empty() ? s_.selected_col_ : s_.sheet_filter_col_, std::string(s_.sheet_filter_buf_.data()));

    if (show_database_) database_browser();
    const float tabs_h = ImGui::GetFrameHeightWithSpacing();
    const float chart_h = s_.live_chart_enabled_ && show_chart_ ? 250.0f : 0.0f;
    sheet_grid(ImGui::GetContentRegionAvail().y - tabs_h - chart_h);
    if (chart_h > 0) sheet_chart();

    for (size_t i = 0; i < s_.workbook_.sheet_count(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (tool(s_.workbook_.sheets()[i].name.c_str(), "Right-click to rename", i == s_.workbook_.active_index())) (void)s_.select_sheet_tab(i);
        if (ImGui::BeginPopupContextItem("rename")) {
            std::string name = s_.workbook_.sheets()[i].name;
            if (ImGui::InputText("Name", &name, ImGuiInputTextFlags_EnterReturnsTrue)) { if (!s_.rename_sheet_tab(i, name)) notify("That name is empty or already in use"); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        next_tool();
    }
    if (tool("+", "New tab")) (void)s_.add_sheet_tab();
}

void WorkspaceGui::sheet_grid(float height) {
    const auto& store = *s_.models_.sheet_store;
    const auto [used_cols, used_rows] = store.used_extent();
    constexpr uint32_t kWindow = 128; // ImGui tables have at most 512 columns: show a window around the selection
    const uint32_t first_col = s_.selected_col_ < kWindow - 8 ? 0 : s_.selected_col_ - (kWindow - 8);
    const uint32_t cols = std::min(kWindow, std::max({26U, used_cols + 3 > first_col ? used_cols + 3 - first_col : 0U, s_.selected_col_ + 2 - first_col}));
    const bool filtered = !s_.active_sheet_filters_.empty();
    const size_t total = std::min(bos::sheets::kMaxSheetRows, std::max({used_rows + 40, s_.selected_row_ + 40, size_t{60}}));
    const std::vector<size_t> visible = filtered ? s_.visible_sheet_rows(used_rows) : std::vector<size_t>{};
    const int rows = static_cast<int>(filtered ? visible.size() : total);
    const size_t sheet = s_.workbook_.active_index();

    if (!ImGui::BeginTable("##grid", static_cast<int>(cols) + 1, ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings, {0, height})) return;
    ImGui::TableSetupScrollFreeze(1 + static_cast<int>(first_col == 0 ? std::min(s_.frozen_cols_, 20U) : 0U), 1 + (filtered ? 0 : static_cast<int>(std::min<size_t>(s_.frozen_rows_, 20))));
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 46);
    for (uint32_t c = 0; c < cols; ++c) ImGui::TableSetupColumn(bos::sheets::FormulaEngine::column_name(first_col + c).c_str(), ImGuiTableColumnFlags_WidthFixed, 104);
    ImGui::TableHeadersRow();

    if (scroll_to_selection_) {
        const float row_h = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2;
        size_t index = s_.selected_row_;
        if (filtered) index = static_cast<size_t>(std::lower_bound(visible.begin(), visible.end(), s_.selected_row_) - visible.begin());
        const float top = static_cast<float>(index) * row_h, view = ImGui::GetWindowHeight() - row_h * (3 + static_cast<float>(s_.frozen_rows_));
        if (top < ImGui::GetScrollY()) ImGui::SetScrollY(top);
        else if (top > ImGui::GetScrollY() + view) ImGui::SetScrollY(top - view);
        const float left = static_cast<float>(s_.selected_col_ - first_col) * 112.0f, width = ImGui::GetWindowWidth() - 180;
        if (left < ImGui::GetScrollX()) ImGui::SetScrollX(left);
        else if (left > ImGui::GetScrollX() + width) ImGui::SetScrollX(left - width);
        scroll_to_selection_ = false;
    }

    ImGuiListClipper clip;
    clip.Begin(rows);
    if (!filtered && s_.frozen_rows_ > 0) clip.IncludeItemsByIndex(0, static_cast<int>(std::min<size_t>(s_.frozen_rows_, 20)));
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const size_t r = filtered ? visible[static_cast<size_t>(i)] : static_cast<size_t>(i);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, im_color(0xFF1A2743U));
            ImGui::TextDisabled("%zu", r + 1);
            for (uint32_t k = 0; k < cols; ++k) {
                if (!ImGui::TableSetColumnIndex(static_cast<int>(k) + 1)) continue;
                const uint32_t c = first_col + k;
                if (const auto bg = s_.evaluate_cell_highlight_argb(c, r)) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, im_color(*bg));
                else if (const auto rule = s_.cell_conditional_bg_color(c, r)) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, im_color(*rule));
                const auto value = store.get_cell(c, r);
                std::string text = s_.format_sheet_cell_display(sheet, c, r);
                std::replace(text.begin(), text.end(), '\n', ' ');
                ImGui::PushID(static_cast<int>(c));
                ImGui::PushID(static_cast<int>(r));
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float width = ImGui::GetContentRegionAvail().x;
                const bool active = c == s_.selected_col_ && r == s_.selected_row_;
                ImGui::Selectable("##c", s_.is_cell_in_selection(c, r));
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        if (ImGui::GetIO().KeyShift) s_.select_sheet_range(s_.selection_anchor_col_, s_.selection_anchor_row_, c, r);
                        else s_.select_sheet_cell(c, r);
                    } else if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && (c != s_.selected_col_ || r != s_.selected_row_)) {
                        s_.select_sheet_range(s_.selection_anchor_col_, s_.selection_anchor_row_, c, r);
                    }
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) focus_formula_ = true;
                }
                const auto options = active ? s_.cell_dropdown_options(c, r) : std::vector<std::string>{};
                if (!options.empty() && ImGui::BeginPopupContextItem("choices")) {
                    for (const auto& o : options) if (ImGui::MenuItem(o.c_str())) (void)s_.commit_formula_bar(o);
                    ImGui::EndPopup();
                }
                const bool number = std::holds_alternative<double>(value);
                if (number && ImGui::CalcTextSize(text.c_str()).x > width) text = "####"; // A cut-off number would be a wrong number
                const bool error = !number && !text.empty() && text[0] == '#' && bos::sheets::FormulaValue::from_cell(value).is_error();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->PushClipRect(pos, {pos.x + width, pos.y + ImGui::GetTextLineHeight()}, true);
                dl->AddText({number ? pos.x + width - ImGui::CalcTextSize(text.c_str()).x : pos.x, pos.y}, im_color(error ? 0xFFF87171U : 0xFFE8EEF9U), text.c_str());
                dl->PopClipRect();
                if (active) dl->AddRect({pos.x - 4, pos.y - 3}, {pos.x + width + 4, pos.y + ImGui::GetTextLineHeight() + 3}, im_color(kAccents[1]), 0, 0, 2);
                ImGui::PopID();
                ImGui::PopID();
            }
        }
    }
    ImGui::EndTable();
}

void WorkspaceGui::sheet_chart() {
    ImGui::BeginChild("##chart", {0, 242}, ImGuiChildFlags_Borders);
    using K = bos::sheets::LiveChartKind;
    for (const auto& [label, kind] : {std::pair{"Bar", K::Bar}, std::pair{"Line", K::Line}, std::pair{"Pie", K::Pie}}) {
        if (ImGui::RadioButton(label, s_.live_chart_.kind == kind)) s_.set_live_chart_kind(kind);
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("Put on a slide")) (void)s_.export_live_chart_to_slide();
    ImGui::SameLine();
    if (ImGui::SmallButton("Close")) s_.live_chart_enabled_ = false;

    // The same drawing code as on slides
    bos::slides::SlideElement el;
    const ImVec2 at = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    el.size = {size.x, size.y};
    el.content = std::string("CHART|") + (s_.live_chart_.kind == K::Bar ? "BAR" : s_.live_chart_.kind == K::Line ? "LINE" : "PIE") + "|" + s_.live_chart_.title + "|";
    for (const auto& p : s_.live_chart_.points) {
        std::string label = p.label;
        for (char& c : label) if (c == ',' || c == '|') c = ' ';
        el.content += label + ":" + bos::sheets::CsvCodec::number_text(p.value) + ",";
    }
    bos::slides::Slide slide;
    slide.elements.push_back(el);
    bos::slides::SlideStyle st;
    st.width = size.x;
    st.height = size.y;
    st.frame = st.progress_bar = false;
    ImFont* font = ImGui::GetFont();
    const auto shapes = bos::slides::SlideScene::build(slide, st, [&](std::string_view t, float s, bool) { return draw_width(font, t, s); });
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (size_t i = 3; i < shapes.size(); ++i) { // Without background, header and accent line
        const auto& p = shapes[i];
        const ImVec2 a(at.x + p.x, at.y + p.y), b(at.x + p.x + p.w, at.y + p.y + p.h);
        if (p.kind == SceneShape::Kind::FillRect) dl->AddRectFilled(a, b, im_color(p.argb));
        else if (p.kind == SceneShape::Kind::StrokeRect) dl->AddRect(a, b, im_color(p.argb), 0, 0, p.size);
        else if (p.kind == SceneShape::Kind::Line) dl->AddLine(a, {at.x + p.w, at.y + p.h}, im_color(p.argb), p.size);
        else if (p.kind == SceneShape::Kind::Text) dl->AddText(font, p.size, a, im_color(p.argb), p.text.c_str());
        else if (p.points.size() == 3) dl->AddTriangleFilled({at.x + p.points[0].x, at.y + p.points[0].y}, {at.x + p.points[1].x, at.y + p.points[1].y}, {at.x + p.points[2].x, at.y + p.points[2].y}, im_color(p.argb));
    }
    ImGui::EndChild();
}

void WorkspaceGui::database_browser() {
    ImGui::BeginChild("##bdb", {0, 170}, ImGuiChildFlags_Borders);
    static std::string dir = ".";
    ImGui::SetNextItemWidth(360);
    const bool enter = ImGui::InputText("Folder", &dir, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Look for .bdb files") || enter) { s_.refresh_bdb_browser(dir); notify(std::to_string(s_.bdb_files_.size()) + " .bdb file(s) found"); }
    if (!s_.bdb_files_.empty()) {
        ImGui::BeginChild("##files", {240, 0});
        for (size_t f = 0; f < s_.bdb_files_.size(); ++f) if (ImGui::Selectable(s_.bdb_files_[f].filename.c_str(), f == s_.selected_bdb_idx_)) s_.select_bdb_file(f);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##query");
        const auto& db = s_.bdb_files_[s_.selected_bdb_idx_];
        for (size_t t = 0; t < db.tables.size(); ++t) {
            if (t > 0) ImGui::SameLine();
            if (ImGui::RadioButton(db.tables[t].table_name.c_str(), t == s_.selected_bdb_table_idx_)) {
                s_.selected_bdb_table_idx_ = t;
                s_.query_spec_.table_name = db.tables[t].table_name;
                s_.query_spec_.selected_columns = db.tables[t].columns;
            }
        }
        ImGui::SetNextItemWidth(150);
        ImGui::InputTextWithHint("##wc", "where column", &s_.query_spec_.where_column);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(60);
        ImGui::InputText("##wo", &s_.query_spec_.where_op);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150);
        ImGui::InputTextWithHint("##wv", "value", &s_.query_spec_.where_value);
        ImGui::TextDisabled("%s", bos::sheets::BDBCatalog::build_sql_formula(s_.query_spec_).c_str());
        if (ImGui::Button("Insert at the selected cell")) (void)s_.execute_query_builder_into_selection();
        ImGui::EndChild();
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------- Slides

void WorkspaceGui::slide_canvas(size_t index, float width, float height, bool interactive) {
    auto& deck = *s_.models_.slide_deck;
    const auto styles = bos::slides::styles_from_properties(deck);
    const auto& st = styles[index];
    float k = std::min(width / st.width, height / st.height);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();

    ImGui::InvisibleButton("##canvas", {std::max(1.0f, width), std::max(1.0f, height)});
    const bool hovered = ImGui::IsItemHovered(), clicked = ImGui::IsItemActivated(), held = ImGui::IsItemActive();
    const bool animated = index == s_.active_slide_idx_ && (interactive || presenting_);
    if (animated) k *= s_.slide_animator_.compute_zoom_scale();
    ImVec2 o(corner.x + (width - st.width * k) / 2, corner.y + (height - st.height * k) / 2);
    if (animated) o.x += static_cast<float>(s_.slide_animator_.compute_offset_x(static_cast<int32_t>(width)));
    const auto at = [&](float x, float y) { return ImVec2(o.x + x * k, o.y + y * k); };

    dl->PushClipRect(corner, {corner.x + width, corner.y + height}, true);
    for (const auto& p : bos::slides::SlideScene::build(deck.slides()[index], st, [&](std::string_view t, float s, bool) { return draw_width(font, t, s); })) {
        const ImU32 c = im_color(p.argb);
        switch (p.kind) {
            case SceneShape::Kind::FillRect: dl->AddRectFilled(at(p.x, p.y), at(p.x + p.w, p.y + p.h), c); break;
            case SceneShape::Kind::StrokeRect: dl->AddRect(at(p.x, p.y), at(p.x + p.w, p.y + p.h), c, 0, 0, std::max(1.0f, p.size * k)); break;
            case SceneShape::Kind::Line: dl->AddLine(at(p.x, p.y), at(p.w, p.h), c, std::max(1.0f, p.size * k)); break;
            case SceneShape::Kind::Text:
                dl->AddText(font, p.size * k, at(p.x, p.y), c, p.text.c_str());
                if (p.bold) dl->AddText(font, p.size * k, at(p.x + 0.8f, p.y), c, p.text.c_str());
                break;
            case SceneShape::Kind::Polygon: if (p.points.size() == 3) dl->AddTriangleFilled(at(p.points[0].x, p.points[0].y), at(p.points[1].x, p.points[1].y), at(p.points[2].x, p.points[2].y), c); break;
        }
    }
    if (animated && s_.slide_animator_.compute_alpha() < 1.0f) dl->AddRectFilled(at(0, 0), at(st.width, st.height), IM_COL32(0, 0, 0, static_cast<int>(255 * (1.0f - s_.slide_animator_.compute_alpha()))));

    if (interactive) {
        auto& slide = deck.slides()[index];
        const ImVec2 m = ImGui::GetIO().MousePos;
        const float mx = (m.x - o.x) / k, my = (m.y - o.y) / k;
        static bool resizing = false, moved = false;
        if (s_.slide_grid_guides_visible_) {
            const auto step = static_cast<float>(s_.slide_grid_spacing_px_);
            for (float x = step; x < st.width; x += step) dl->AddLine(at(x, 0), at(x, st.height), IM_COL32(148, 163, 184, 40));
            for (float y = step; y < st.height; y += step) dl->AddLine(at(0, y), at(st.width, y), IM_COL32(148, 163, 184, 40));
            dl->AddLine(at(st.width / 2, 0), at(st.width / 2, st.height), IM_COL32(56, 189, 248, 130));
            dl->AddLine(at(0, st.height / 2), at(st.width, st.height / 2), IM_COL32(56, 189, 248, 130));
        }
        auto& sel = s_.selected_slide_element_;
        if (sel && *sel >= slide.elements.size()) sel.reset();
        const auto on_handle = [&] {
            if (!sel) return false;
            const auto& e = slide.elements[*sel];
            return std::abs(mx - e.position.x - e.size.x) * k < 9 && std::abs(my - e.position.y - e.size.y) * k < 9;
        };
        if (hovered && on_handle()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        if (clicked) {
            moved = false;
            resizing = on_handle();
            if (!resizing) (void)s_.select_slide_element_at(mx, my);
        }
        if (held && sel && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3)) {
            if (!moved) { s_.push_slide_undo(); moved = true; }
            auto& e = slide.elements[*sel];
            if (resizing) e.size = {std::max(40.0f, mx - e.position.x), std::max(30.0f, my - e.position.y)};
            else e.position = {std::clamp(mx - s_.drag_offset_x_, 0.0f, st.width - 20), std::clamp(my - s_.drag_offset_y_, 0.0f, st.height - 20)};
        }
        if (ImGui::IsItemDeactivated()) s_.end_element_drag();
        if (sel) {
            const auto& e = slide.elements[*sel];
            dl->AddRect(at(e.position.x, e.position.y), at(e.position.x + e.size.x, e.position.y + e.size.y), im_color(0xFFFBBF24U), 0, 0, 2);
            const ImVec2 h = at(e.position.x + e.size.x, e.position.y + e.size.y);
            dl->AddRectFilled({h.x - 5, h.y - 5}, {h.x + 5, h.y + 5}, im_color(0xFFFBBF24U));
        }
    }
    dl->PopClipRect();
}

void WorkspaceGui::slides_view() {
    if (!s_.models_.slide_deck) return;
    auto& deck = *s_.models_.slide_deck;
    if (tool("+ Slide")) (void)s_.add_new_slide("New Slide");
    if (deck.slides().empty()) { ImGui::TextDisabled("This deck has no slides yet."); return; }
    next_tool();
    if (tool("Duplicate")) (void)s_.duplicate_active_slide();
    next_tool();
    if (tool("Up", "Move this slide up")) (void)s_.move_active_slide_up();
    next_tool();
    if (tool("Down", "Move this slide down")) (void)s_.move_active_slide_down();
    next_tool();
    if (tool("Delete", "Delete this slide")) { (void)s_.delete_active_slide(); if (deck.slides().empty()) return; }
    ImGui::SameLine(0, 22);
    if (tool("+ Text")) (void)s_.add_text_element("- First point\n- Second point");
    next_tool();
    if (tool("+ Diagram", "Mermaid flowchart")) {
        s_.push_slide_undo();
        deck.slides()[s_.active_slide_idx_].add_mermaid({60, 130}, {s_.slide_width() - 120, 500}, "graph LR\nA[Start] --> B{Check}\nB -->|yes| C[Done]\nB -->|no| A");
        s_.selected_slide_element_ = deck.slides()[s_.active_slide_idx_].elements.size() - 1;
    }
    next_tool();
    if (tool("Layout...")) ImGui::OpenPopup("layout");
    if (ImGui::BeginPopup("layout")) {
        using L = WorkspaceShell::SlideLayoutKind;
        ImGui::TextDisabled("Replaces what is on the slide (undo brings it back)");
        if (ImGui::MenuItem("Title")) (void)s_.apply_slide_layout_template(L::Title, "Subtitle");
        if (ImGui::MenuItem("Two columns")) (void)s_.apply_slide_layout_template(L::TwoColumn);
        if (ImGui::MenuItem("Full diagram")) (void)s_.apply_slide_layout_template(L::FullChart, "graph TD\nA[Idea] --> B[Plan]\nB --> C[Build]");
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 22);
    if (tool("Present", "Full window: arrows or click to move, Esc to leave (F5)")) { presenting_ = true; s_.start_presenter_timer(); s_.select_slide_with_transition(s_.active_slide_idx_); }
    next_tool();
    if (tool("Notes view", "Show timer and notes while presenting", s_.presenter_view_open_)) s_.set_presenter_view(!s_.presenter_view_open_);
    next_tool();
    if (tool(s_.rehearsal_mode_active_ ? "Stop rehearsal" : "Rehearse", "Advance the slides automatically")) { if (s_.rehearsal_mode_active_) s_.stop_rehearsal_mode(); else s_.start_rehearsal_mode(5000); }
    next_tool();
    if (tool("Overview", "All slides", s_.slide_overview_mode_)) s_.set_slide_overview_mode(!s_.slide_overview_mode_);

    s_.store_slide_properties();
    const float ratio = 720.0f / s_.slide_width();
    if (s_.slide_overview_mode_) {
        ImGui::BeginChild("##overview");
        const float w = 280;
        const int per_row = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (w + 12)));
        for (size_t i = 0; i < deck.slides().size(); ++i) {
            if (i % static_cast<size_t>(per_row) != 0) ImGui::SameLine(0, 12);
            ImGui::PushID(static_cast<int>(i));
            slide_canvas(i, w, w * ratio, false);
            if (ImGui::IsItemClicked()) { s_.select_slide_with_transition(i); s_.slide_overview_mode_ = false; }
            ImGui::PopID();
        }
        ImGui::EndChild();
        return;
    }

    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("##thumbs", {176, h});
    for (size_t i = 0; i < deck.slides().size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        slide_canvas(i, 156, 156 * ratio, false);
        if (ImGui::IsItemClicked()) s_.select_slide_with_transition(i);
        if (i == s_.active_slide_idx_) ImGui::GetWindowDrawList()->AddRect({p.x - 1, p.y - 1}, {p.x + 157, p.y + 156 * ratio + 1}, im_color(kAccents[2]), 0, 0, 3);
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    const float side = ImGui::GetContentRegionAvail().x > 760 ? 320.0f : 0.0f;
    ImGui::BeginChild("##stage", {side > 0 ? ImGui::GetContentRegionAvail().x - side - 8 : 0, h}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    const float notes_h = 96;
    slide_canvas(s_.active_slide_idx_, ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - notes_h - 8, true);
    std::string notes = s_.active_slide_notes();
    if (ImGui::InputTextMultiline("##notes", &notes, {-1, notes_h})) s_.set_active_slide_notes(notes);
    if (notes.empty() && !ImGui::IsItemActive()) ImGui::GetWindowDrawList()->AddText({ImGui::GetItemRectMin().x + 10, ImGui::GetItemRectMin().y + 6}, im_color(0xFF93A3C2U), "Speaker notes");
    ImGui::EndChild();
    if (side > 0) {
        ImGui::SameLine();
        ImGui::BeginChild("##inspector", {side, h}, ImGuiChildFlags_Borders);
        slide_inspector();
        ImGui::EndChild();
    }
}

void WorkspaceGui::slide_inspector() {
    auto& slide = s_.models_.slide_deck->slides()[s_.active_slide_idx_];
    // Text fields record one undo step when editing begins
    const auto undo_point = [&] { if (ImGui::IsItemActivated()) s_.push_slide_undo(); };
    ImGui::SeparatorText("Slide");
    ImGui::SetNextItemWidth(-1);
    std::string title = slide.title;
    const bool title_changed = ImGui::InputTextWithHint("##title", "Title", &title);
    undo_point();
    if (title_changed) { slide.title = title; s_.sync_slide_buffers_from_model(); }

    const auto effect = s_.get_slide_transition(s_.active_slide_idx_).effect;
    int fx = static_cast<int>(effect);
    if (ImGui::Combo("Transition", &fx, "None\0Fade\0Slide left\0Zoom\0")) { s_.set_slide_transition(s_.active_slide_idx_, static_cast<bos::slides::TransitionEffect>(fx)); s_.slide_animator_.trigger(s_.get_slide_transition(s_.active_slide_idx_)); }
    int ms = static_cast<int>(s_.slide_transition_duration_ms_);
    if (ImGui::SliderInt("ms", &ms, 50, 5000)) { s_.set_slide_transition_duration_ms(static_cast<uint32_t>(ms)); s_.set_slide_transition(s_.active_slide_idx_, static_cast<bos::slides::TransitionEffect>(fx)); }

    using G = WorkspaceShell::SlideGradientPreset;
    const auto bg = s_.slide_background_style();
    int preset = bg.has_override ? static_cast<int>(bg.gradient) : 0;
    if (ImGui::Combo("Background", &preset, "Theme\0Cosmic indigo\0Sunset\0Aurora\0Steel\0")) { s_.push_slide_undo(); s_.set_slide_gradient_preset(static_cast<G>(preset)); }
    ImVec4 color = im_vec(bg.has_override ? bg.top_argb : s_.slide_master_palette().canvas_bg_argb);
    if (ImGui::ColorEdit3("Solid colour", &color.x, ImGuiColorEditFlags_NoInputs)) {
        const auto part = [](float f) { return static_cast<uint32_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
        s_.set_slide_background_color(0xFF000000U | (part(color.x) << 16) | (part(color.y) << 8) | part(color.z));
    }

    if (s_.selected_slide_element_ && *s_.selected_slide_element_ < slide.elements.size()) {
        auto& el = slide.elements[*s_.selected_slide_element_];
        const bool diagram = el.kind == bos::slides::ElementKind::MermaidDiagram;
        ImGui::SeparatorText(diagram ? "Diagram (Mermaid)" : bos::slides::SlideScene::parse_chart(el.content) ? "Chart" : "Text");
        std::string content = el.content;
        const bool edited = ImGui::InputTextMultiline("##content", &content, {-1, 150});
        undo_point();
        if (edited) el.content = content;
        float box[4] = {el.position.x, el.position.y, el.size.x, el.size.y};
        const bool resized = ImGui::DragFloat4("x y w h", box, 1.0f, 0.0f, 1280.0f, "%.0f");
        undo_point();
        if (resized) { el.position = {box[0], box[1]}; el.size = {std::max(20.0f, box[2]), std::max(20.0f, box[3])}; }
        if (ImGui::Button("Remove")) (void)s_.delete_selected_element();
    } else {
        ImGui::TextDisabled("Click something on the slide to edit it.");
    }

    ImGui::SeparatorText("Whole deck");
    int theme = static_cast<int>(s_.active_slide_theme_);
    if (ImGui::Combo("Theme", &theme, "Dark nebula\0Solarized light\0Blueprint\0")) { s_.push_slide_undo(); s_.set_slide_master_theme(static_cast<bos::slides::SlideThemeKind>(theme)); }
    int aspect = static_cast<int>(s_.slide_aspect_ratio_);
    if (ImGui::Combo("Format", &aspect, "16:9\0" "4:3\0")) s_.set_slide_aspect_ratio(static_cast<WorkspaceShell::SlideAspectRatio>(aspect));
    ImVec4 accent = im_vec(s_.slide_master_typo_.accent_argb);
    if (ImGui::ColorEdit3("Accent", &accent.x, ImGuiColorEditFlags_NoInputs)) s_.set_slide_master_accent_color(0xFF000000U | (static_cast<uint32_t>(accent.x * 255) << 16) | (static_cast<uint32_t>(accent.y * 255) << 8) | static_cast<uint32_t>(accent.z * 255));
    ImGui::SameLine();
    if (ImGui::SmallButton("Theme's own")) s_.reset_slide_master_typography();
    int ts = s_.slide_master_typo_.title_font_scale, bs = s_.slide_master_typo_.body_font_scale;
    if (ImGui::SliderInt("Title size", &ts, 1, 4) | static_cast<int>(ImGui::SliderInt("Text size", &bs, 1, 3))) s_.set_slide_master_font_scales(static_cast<uint8_t>(ts), static_cast<uint8_t>(bs));
    int align = static_cast<int>(s_.slide_title_alignment_), bullet = static_cast<int>(s_.slide_bullet_style_);
    if (ImGui::Combo("Title", &align, "Left\0Centre\0Right\0")) s_.set_slide_title_alignment(static_cast<WorkspaceShell::SlideTitleAlignment>(align));
    if (ImGui::Combo("Bullets", &bullet, "Dot\0Square\0Arrow\0")) s_.set_slide_bullet_style(static_cast<WorkspaceShell::SlideBulletStyle>(bullet));
    ImGui::InputTextWithHint("Footer", "none", &s_.slide_footer_text_);
    std::string mark = s_.slide_watermark_;
    if (ImGui::InputTextWithHint("Watermark", "none", &mark)) s_.set_slide_watermark(mark);
    ImGui::Checkbox("Numbers", &s_.show_slide_numbers_);
    ImGui::SameLine();
    ImGui::Checkbox("Frame", &s_.slide_frame_visible_);
    ImGui::SameLine();
    ImGui::Checkbox("Progress", &s_.slide_progress_bar_visible_);
    ImGui::Checkbox("Date", &s_.slide_date_visible_);
    if (s_.slide_date_visible_) { ImGui::SameLine(); ImGui::SetNextItemWidth(130); ImGui::InputText("##date", &s_.slide_date_text_); }
    ImGui::Checkbox("Guides", &s_.slide_grid_guides_visible_);
    if (s_.slide_grid_guides_visible_) { ImGui::SameLine(); ImGui::SetNextItemWidth(130); ImGui::SliderInt("px", &s_.slide_grid_spacing_px_, 16, 160); }
}

// ---------------------------------------------------------------- Mail

void WorkspaceGui::mail_view() {
    if (!s_.models_.mail_store) return;
    using F = WorkspaceShell::MailFolder;
    if (tool("Write")) { s_.clear_mail_compose(); s_.apply_mail_signature_to_compose(); show_compose_ = true; }
    next_tool();
    ImGui::BeginDisabled(!jobs_.empty());
    if (tool("Fetch", "Get new messages from the server")) start_mail_fetch();
    ImGui::EndDisabled();
    next_tool();
    if (tool("Account...")) show_account_ = true;
    ImGui::SameLine(0, 22);
    if (tool("Mark all read")) (void)s_.mark_all_filtered_mail_read();
    next_tool();
    bool threads = s_.mail_thread_grouping_;
    if (ImGui::Checkbox("Threads", &threads)) s_.set_mail_thread_grouping(threads);
    next_tool();
    int filter = static_cast<int>(s_.active_mail_priority_filter_);
    ImGui::SetNextItemWidth(130);
    if (ImGui::Combo("##prio", &filter, "Any priority\0High\0Normal\0Low\0")) s_.set_mail_priority_filter(static_cast<WorkspaceShell::MailPriorityFilter>(filter));
    next_tool();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##search", "Search sender, subject and text", s_.mail_search_buf_.data(), s_.mail_search_buf_.size())) s_.selected_mail_idx_ = 0;

    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("##folders", {150, h});
    for (const F f : {F::Inbox, F::Starred, F::Sent, F::Drafts, F::Archive}) {
        const size_t unread = f == F::Drafts ? 0 : s_.unread_mail_count(f);
        const std::string label = s_.mail_folder_badge_label(f) + (unread > 0 ? "  \xE2\x80\xA2 " + std::to_string(unread) : "") + "###f" + std::to_string(static_cast<int>(f));
        if (ImGui::Selectable(label.c_str(), s_.active_mail_folder_ == f)) s_.set_mail_folder(f);
    }
    if (!s_.mail_sender_domain_filter_.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("Only %s", s_.mail_sender_domain_filter_.c_str());
        if (ImGui::SmallButton("Show all senders")) s_.clear_mail_sender_domain_filter();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##list", {330, h}, ImGuiChildFlags_Borders);
    if (s_.active_mail_folder_ == F::Drafts) {
        for (size_t i = 0; i < s_.mail_drafts_.size(); ++i) {
            const auto& d = s_.mail_drafts_[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(((d.subject.empty() ? "(no subject)" : d.subject) + "\n" + (d.to.empty() ? "(no recipient)" : d.to)).c_str())) { (void)s_.load_mail_draft(i); show_compose_ = true; }
            if (ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Delete draft")) { (void)s_.delete_mail_draft(i); ImGui::EndPopup(); ImGui::PopID(); break; } ImGui::EndPopup(); }
            ImGui::PopID();
        }
        if (s_.mail_drafts_.empty()) ImGui::TextDisabled("No drafts");
    } else {
        const auto msgs = s_.filtered_mail_messages();
        const auto* base = s_.models_.mail_store->messages().data();
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(msgs.size()));
        while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const auto* m = msgs[static_cast<size_t>(i)];
            const auto store = static_cast<size_t>(m - base);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::Selectable("##m", static_cast<size_t>(i) == s_.selected_mail_idx_, 0, {0, 40})) { s_.selected_mail_idx_ = static_cast<size_t>(i); s_.set_mail_unread(store, false); }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const bool unread = s_.is_mail_unread(store);
            if (s_.mail_priority(store) != WorkspaceShell::MailPriority::Normal) dl->AddRectFilled({p.x - 6, p.y + 2}, {p.x - 3, p.y + 38}, im_color(s_.mail_priority_argb(store)));
            std::string who = s_.active_mail_folder_ == F::Sent ? "To " + m->to : m->from;
            if (const size_t lt = who.find(" <"); lt != std::string::npos && lt > 3) who.resize(lt);
            dl->AddText({p.x + 2, p.y + 2}, im_color(unread ? 0xFFFFFFFFU : 0xFFB6C3DCU), ((unread ? "\xE2\x80\xA2 " : "") + who).c_str());
            dl->AddText({p.x + 2, p.y + 21}, im_color(unread ? 0xFFFDE68AU : 0xFF93A3C2U), m->subject.empty() ? "(no subject)" : m->subject.c_str());
            if (s_.is_mail_starred(store)) dl->AddText({p.x + ImGui::GetContentRegionAvail().x - 12, p.y + 2}, im_color(0xFFFBBF24U), "*");
            ImGui::PopID();
        }
        if (msgs.empty()) ImGui::TextDisabled("No messages here");
    }
    ImGui::EndChild();
    ImGui::SameLine();
    mail_reader(h);
}

void WorkspaceGui::mail_reader(float height) {
    ImGui::BeginChild("##reader", {0, height}, ImGuiChildFlags_Borders);
    const auto store = s_.selected_mail_store_index();
    if (!store) { ImGui::EndChild(); return; }
    const auto* m = s_.selected_mail();
    using P = WorkspaceShell::MailPriority;
    if (tool("Reply")) { if (s_.reply_to_selected_mail()) show_compose_ = true; }
    next_tool();
    if (tool("Forward")) { if (s_.forward_selected_mail()) show_compose_ = true; }
    next_tool();
    if (tool(s_.is_mail_starred(*store) ? "Unstar" : "Star")) s_.toggle_mail_starred(*store);
    next_tool();
    if (tool(s_.is_mail_archived(*store) ? "Unarchive" : "Archive")) { s_.toggle_mail_archived(*store); ImGui::EndChild(); return; }
    next_tool();
    if (tool("More...")) ImGui::OpenPopup("more");
    if (ImGui::BeginPopup("more")) {
        if (ImGui::MenuItem("Mark as unread")) s_.set_mail_unread(*store, true);
        for (const auto& [label, prio] : {std::pair{"High priority", P::High}, std::pair{"Normal priority", P::Normal}, std::pair{"Low priority", P::Low}}) {
            if (ImGui::MenuItem(label, nullptr, s_.mail_priority(*store) == prio)) s_.set_mail_priority(*store, prio);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Remind me tomorrow at 9:00")) s_.snooze_mail_message(*store, "Tomorrow 09:00");
        if (s_.mail_snooze_reminder(*store) && ImGui::MenuItem("Clear reminder")) s_.unsnooze_mail_message(*store);
        if (ImGui::MenuItem("Tag [ACTION]")) (void)s_.prefix_selected_mail_subject("ACTION");
        if (ImGui::MenuItem("Tag [APPROVED]")) (void)s_.prefix_selected_mail_subject("APPROVED");
        if (ImGui::MenuItem("Remove tags")) (void)s_.strip_selected_mail_subject_prefixes();
        ImGui::Separator();
        const auto from = bos::mail::mime::addresses(m->from);
        if (!from.empty()) {
            if (ImGui::MenuItem("Only show this sender's domain")) s_.set_mail_sender_domain_filter(from[0].substr(from[0].rfind('@')));
            if (ImGui::MenuItem("Add sender to contacts")) s_.add_mail_contact(m->from.substr(0, m->from.find(" <")), from[0]);
        }
        ImGui::Separator();
        using Q = WorkspaceShell::MailQuickReplyPreset;
        for (const auto& [label, preset] : {std::pair{"Quick reply: go ahead", Q::AcknowledgedGo}, std::pair{"Quick reply: hold", Q::HoldReview}, std::pair{"Quick reply: approved", Q::ApprovedSignOff}}) {
            if (ImGui::MenuItem(label) && s_.apply_mail_quick_reply(preset)) show_compose_ = true;
        }
        ImGui::EndPopup();
    }
    m = s_.selected_mail(); // The popup may have changed the filter
    if (m == nullptr) { ImGui::EndChild(); return; }
    ImGui::PushTextWrapPos();
    ImGui::Spacing();
    ImGui::TextColored(im_vec(0xFFFDE68AU), "%s", m->subject.c_str());
    ImGui::TextDisabled("From %s", m->from.c_str());
    ImGui::TextDisabled("To %s%s%s", m->to.c_str(), m->cc.empty() ? "" : "   Cc ", m->cc.c_str());
    const auto stats = s_.selected_mail_stats();
    ImGui::TextDisabled("%s   %zu words, about %zu min", m->timestamp_unix_ms != 0 ? bos::mail::mime::format_date(m->timestamp_unix_ms).c_str() : "No date", stats.word_count, stats.reading_time_minutes);
    if (const auto r = s_.mail_snooze_reminder(*store)) ImGui::TextColored(im_vec(0xFFF59E0BU), "Reminder: %s", r->c_str());
    for (size_t i = 0; i < m->attachments.size(); ++i) {
        const auto& a = m->attachments[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%s (%zu KB)", a.filename.c_str(), (a.data.size() + 1023) / 1024);
        ImGui::SameLine();
        if (ImGui::SmallButton("Save")) {
            // The sender chooses this name: only its last part, with harmless characters, is used
            const auto target = s_.export_target(bos::core::NativeFileDialog::safe_name(std::filesystem::path(a.filename).filename().string()));
            std::error_code ec;
            if (std::filesystem::exists(target, ec)) notify("There already is a file " + target.string());
            else {
                std::ofstream out(target, std::ios::binary);
                out.write(reinterpret_cast<const char*>(a.data.data()), static_cast<std::streamsize>(a.data.size()));
                notify(out.good() ? "Saved " + target.string() : "Could not write " + target.string());
            }
        }
        ImGui::PopID();
    }
    ImGui::SetNextItemWidth(200);
    std::string find = s_.mail_body_find_query_;
    if (ImGui::InputTextWithHint("##find", "Find in this message", &find)) s_.set_mail_body_find_query(find);
    if (!find.empty()) { ImGui::SameLine(); ImGui::TextDisabled("%zu match(es)", s_.count_selected_mail_matches()); }
    ImGui::Separator();
    const std::string needle = WorkspaceShell::to_lower_copy(find);
    for (const auto& l : bos::mail::MailPreviewRenderer::render_body(m->body_html.empty() ? m->body_plain : m->body_html)) {
        using L = bos::mail::PreviewLineKind;
        uint32_t c = l.kind == L::Heading ? 0xFF7DD3FCU : l.kind == L::Quote ? 0xFF93A3C2U : 0xFFE8EEF9U;
        if (!needle.empty() && WorkspaceShell::to_lower_copy(l.text).find(needle) != std::string::npos) c = 0xFFFBBF24U;
        ImGui::PushStyleColor(ImGuiCol_Text, im_color(c));
        ImGui::TextUnformatted(l.text.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
}

void WorkspaceGui::compose_window() {
    bool open = true;
    ImGui::SetNextWindowSize({720, 600}, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::Begin("New message", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::InputText("From", s_.mail_from_buf_.data(), s_.mail_from_buf_.size());
    ImGui::InputText("To", s_.mail_to_buf_.data(), s_.mail_to_buf_.size());
    const std::string to = s_.mail_to_buf_.data();
    const size_t comma = to.find_last_of(",;");
    std::string part = comma == std::string::npos ? to : to.substr(comma + 1);
    while (part.starts_with(' ')) part.erase(0, 1);
    if (part.size() >= 2 && part.find('@') == std::string::npos) { // Suggestions for the address being typed
        int n = 0;
        for (const auto& c : s_.suggest_mail_recipients(part)) {
            if (n++ == 4) break;
            if (n > 1) ImGui::SameLine();
            if (ImGui::SmallButton(c.email.c_str())) s_.apply_mail_recipient_suggestion((comma == std::string::npos ? "" : to.substr(0, comma + 1) + " ") + c.email);
        }
    }
    if (!s_.mail_cc_bcc_visible_ && s_.mail_cc_buf_[0] == '\0' && s_.mail_bcc_buf_[0] == '\0') {
        if (ImGui::SmallButton("Cc / Bcc")) s_.mail_cc_bcc_visible_ = true;
    } else {
        ImGui::InputText("Cc", s_.mail_cc_buf_.data(), s_.mail_cc_buf_.size());
        ImGui::InputText("Bcc", s_.mail_bcc_buf_.data(), s_.mail_bcc_buf_.size());
    }
    ImGui::InputText("Subject", s_.mail_subj_buf_.data(), s_.mail_subj_buf_.size());
    ImGui::InputTextMultiline("##body", s_.mail_body_buf_.data(), s_.mail_body_buf_.size(), {-1, -112});
    for (size_t i = 0; i < s_.compose_attachments_.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (i > 0) ImGui::SameLine();
        if (ImGui::SmallButton((s_.compose_attachments_[i].filename + "  x").c_str())) { s_.compose_attachments_.erase(s_.compose_attachments_.begin() + static_cast<std::ptrdiff_t>(i)); ImGui::PopID(); break; }
        ImGui::PopID();
    }
    ImGui::SetNextItemWidth(340);
    const bool enter = ImGui::InputTextWithHint("##attach", "Path of a file to attach", &attach_path_, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Attach") || enter) && !attach_path_.empty()) { if (s_.attach_file_to_compose(attach_path_)) attach_path_.clear(); else notify("Could not read " + attach_path_); }
    ImGui::Separator();
    ImGui::BeginDisabled(!jobs_.empty());
    if (ImGui::Button("Send")) start_mail_send();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("File under Sent", {0, 0})) { if (s_.send_composed_mail(false)) open = false; }
    ImGui::SetItemTooltip("Keeps the message here without sending it");
    ImGui::SameLine();
    if (ImGui::Button("Save draft")) { (void)s_.save_mail_draft(); notify("Draft saved"); }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", s_.mail_status_message().c_str());
    ImGui::End();
    if (!open) { // Closing keeps what was written as a draft
        if (s_.mail_body_buf_[0] != '\0' || s_.mail_subj_buf_[0] != '\0') (void)s_.save_mail_draft();
        s_.clear_mail_compose();
        show_compose_ = false;
    }
}

void WorkspaceGui::account_window() {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::Begin("Mail account", &show_account_, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    auto& a = s_.mail_account_;
    ImGui::InputText("Address", &a.address);
    ImGui::InputTextWithHint("User name", "same as address", &a.username);
    ImGui::InputText("Password", &a.password, ImGuiInputTextFlags_Password);
    ImGui::TextDisabled("The password is kept in memory only and asked for again next time.");
    int imap = a.imap_port, smtp = a.smtp_port;
    ImGui::InputText("Incoming (IMAP) server", &a.imap_host);
    if (ImGui::InputInt("IMAP port", &imap, 0)) a.imap_port = static_cast<uint16_t>(std::clamp(imap, 1, 65535));
    ImGui::InputText("Outgoing (SMTP) server", &a.smtp_host);
    if (ImGui::InputInt("SMTP port", &smtp, 0)) a.smtp_port = static_cast<uint16_t>(std::clamp(smtp, 1, 65535));
    if (ImGui::Checkbox("STARTTLS (ports 143 and 587) instead of direct TLS", &a.starttls)) { a.imap_port = a.starttls ? 143 : 993; a.smtp_port = a.starttls ? 587 : 465; }
    ImGui::InputTextWithHint("Extra certificate file", "only for a private server", &a.ca_file);
    ImGui::InputTextMultiline("Signature", &s_.mail_signature_, {0, 60});
    ImGui::Separator();
    static std::string store_password;
    ImGui::InputTextWithHint("Mail file password", "none: saved unencrypted", &store_password, ImGuiInputTextFlags_Password);
    if (ImGui::Button("Save settings")) {
        s_.set_mail_account(a);
        const auto file = bos::core::CrashRecoveryDaemon::default_recovery_dir().parent_path() / "mail_account.txt";
        s_.set_mail_encryption_password(store_password);
        notify(s_.save_mail_account(file) ? "Account settings saved" : "Could not write " + file.string());
        show_account_ = false;
    }
    if (!store_password.empty() && !bos::core::CryptoBox::available()) ImGui::TextColored(im_vec(0xFFF87171U), "This build has no OpenSSL: encrypted mail files cannot be saved.");
    ImGui::End();
}

void WorkspaceGui::start_mail_fetch() {
    if (s_.mail_account_.imap_host.empty() || s_.mail_account_.password.empty()) { show_account_ = true; notify("Enter the mail account first"); return; }
    auto job = std::make_shared<MailJob>();
    job->endpoint = s_.imap_endpoint();
    jobs_.push_back(job);
    std::thread([job] {
        bos::mail::IMAPClient client;
        job->ok = client.fetch_inbox(job->endpoint, job->incoming);
        job->error = client.error();
        job->done = true;
    }).detach();
}

void WorkspaceGui::start_mail_send() {
    if (s_.mail_account_.smtp_host.empty()) { show_account_ = true; notify("Enter the mail account first"); return; }
    auto msg = s_.composed_message();
    if (!msg) return;
    auto job = std::make_shared<MailJob>();
    job->sending = true;
    job->endpoint = s_.smtp_endpoint();
    job->outgoing = std::move(*msg);
    jobs_.push_back(job);
    s_.set_mail_status("Sending...");
    std::thread([job] {
        bos::mail::SMTPClient client;
        job->ok = client.send_message(job->endpoint, job->outgoing);
        job->error = client.error();
        job->done = true;
    }).detach();
}

void WorkspaceGui::poll_mail_jobs() {
    for (size_t i = 0; i < jobs_.size();) {
        const auto job = jobs_[i];
        if (!job->done) { ++i; continue; }
        jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(i));
        if (job->sending) {
            if (job->ok) { s_.finish_composed_mail(std::move(job->outgoing)); show_compose_ = false; s_.set_mail_status("Message sent"); }
            else s_.set_mail_status("Not sent: " + job->error); // The form keeps the message
        } else if (job->ok) {
            size_t added = 0;
            for (auto& m : job->incoming) if (!s_.models_.mail_store->contains(m.message_id)) { s_.models_.mail_store->add_message(std::move(m)); ++added; }
            (void)s_.apply_mail_auto_priority_rules();
            s_.set_mail_status(std::to_string(added) + " new message(s)");
        } else s_.set_mail_status("Could not fetch mail: " + job->error);
        notify(s_.mail_status_message());
    }
}

// ---------------------------------------------------------------- Overlays

void WorkspaceGui::find_bar() {
    if (focus_find_) { ImGui::SetKeyboardFocusHere(); focus_find_ = false; }
    ImGui::SetNextItemWidth(240);
    const bool enter = ImGui::InputTextWithHint("##find", "Find", s_.find_term_buf_.data(), s_.find_term_buf_.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240);
    ImGui::InputTextWithHint("##replace", "Replace with", s_.replace_term_buf_.data(), s_.replace_term_buf_.size());
    ImGui::SameLine();
    if (ImGui::Button("Next") || enter) { (void)s_.find_next_match(); scroll_to_selection_ = true; if (enter) focus_find_ = true; }
    ImGui::SameLine();
    if (ImGui::Button("Replace all")) (void)s_.replace_all_matches();
    ImGui::SameLine();
    if (ImGui::Button("Close")) s_.close_find_replace();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", s_.find_status_buf_.data());
}

void WorkspaceGui::palette_popup() {
    if (!s_.command_palette_open_) return;
    const ImVec2 c = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos({c.x, 90}, ImGuiCond_Always, {0.5f, 0});
    ImGui::SetNextWindowSize({620, 460});
    if (focus_palette_) ImGui::SetNextWindowFocus();
    ImGui::Begin("##palette", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    if (focus_palette_) { ImGui::SetKeyboardFocusHere(); focus_palette_ = false; }
    ImGui::SetNextItemWidth(-1);
    static size_t cursor = 0;
    if (ImGui::InputTextWithHint("##q", "Type a command", s_.command_palette_buf_.data(), s_.command_palette_buf_.size())) { s_.refresh_command_palette(); cursor = 0; }
    const size_t n = s_.filtered_palette_cmds_.size();
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && cursor + 1 < n) ++cursor;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && cursor > 0) --cursor;
    cursor = n == 0 ? 0 : std::min(cursor, n - 1);
    std::string chosen;
    if (confirm_key() && n > 0) chosen = s_.filtered_palette_cmds_[cursor].id;
    ImGui::BeginChild("##list");
    for (size_t i = 0; i < n; ++i) {
        if (ImGui::Selectable(s_.filtered_palette_cmds_[i].title.c_str(), i == cursor)) chosen = s_.filtered_palette_cmds_[i].id;
        if (i == cursor && (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow))) ImGui::SetScrollHereY();
    }
    ImGui::EndChild();
    ImGui::End();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) s_.close_command_palette();
    if (chosen.empty()) return;
    cursor = 0;
    if (chosen == "file.open") { s_.close_command_palette(); open(); return; }
    if (chosen == "file.save") { s_.close_command_palette(); save(false); return; }
    s_.last_export_path_.clear();
    const bool ok = s_.execute_palette_command(chosen);
    if (!s_.last_export_path_.empty()) notify((ok ? "Saved " : "Could not write ") + s_.last_export_path_.string());
    else if (!ok) notify("That command has nothing to work on right now");
    if (chosen == "suite.global_search") focus_palette_ = true;
}

void WorkspaceGui::search_popup() {
    if (!s_.global_search_open_) return;
    const ImVec2 c = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos({c.x, 90}, ImGuiCond_Always, {0.5f, 0});
    ImGui::SetNextWindowSize({760, 460});
    if (focus_palette_) ImGui::SetNextWindowFocus();
    ImGui::Begin("##search", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    if (focus_palette_) { ImGui::SetKeyboardFocusHere(); focus_palette_ = false; }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##q", "Search documents, cells, slides and mail", s_.global_search_buf_.data(), s_.global_search_buf_.size())) s_.refresh_global_search_results();
    ImGui::BeginChild("##hits");
    std::optional<size_t> chosen;
    for (size_t i = 0; i < s_.global_search_hits_.size(); ++i) {
        const auto& h = s_.global_search_hits_[i];
        std::string snippet = h.snippet;
        std::replace(snippet.begin(), snippet.end(), '\n', ' ');
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(im_vec(kAccents[static_cast<size_t>(h.app)]), "%s", kAppNames[static_cast<size_t>(h.app)]);
        ImGui::SameLine(70);
        if (ImGui::Selectable((h.location + "   " + snippet).c_str()) || (i == 0 && confirm_key())) chosen = i;
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) s_.close_global_search();
    if (chosen) { const auto hit = s_.global_search_hits_[*chosen]; s_.disable_split_pane(); s_.jump_to_global_hit(hit); scroll_to_selection_ = true; }
}

void WorkspaceGui::recovery_popup() {
    if (!s_.pending_crash_recovery_) return;
    ImGui::OpenPopup("Restore your work?");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal("Restore your work?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("The last session did not end normally. An automatic copy of the documents is available.");
    static std::string password;
    static const bool encrypted = s_.recovery_password_missing(""); // Checked once: deriving the key is slow on purpose
    if (encrypted) ImGui::InputText("Mail file password", &password, ImGuiInputTextFlags_Password);
    const bool restore = ImGui::Button("Restore");
    if (restore && encrypted && s_.recovery_password_missing(password)) notify("That is not the mail file password");
    else if (restore) {
        if (encrypted) s_.set_mail_encryption_password(password);
        notify(s_.recover_from_crash_snapshot() ? "Restored the automatic copy" : "The automatic copy could not be read");
        s_.pending_crash_recovery_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Discard it")) { s_.finish_clean_session(); ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
}

void WorkspaceGui::quit_popup() {
    if (!ask_quit_) return;
    if (!ImGui::IsPopupOpen("Quit without saving?")) {
        if (document_fingerprint() == saved_fingerprint_) { running_ = false; return; }
        ImGui::OpenPopup("Quit without saving?");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal("Quit without saving?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("Something changed since the last save. Each app saves its own document.");
    if (ImGui::Button("Go back")) { ask_quit_ = false; ImGui::CloseCurrentPopup(); }
    ImGui::SameLine();
    if (ImGui::Button("Quit anyway")) { running_ = false; ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
}

} // namespace bos::ui
