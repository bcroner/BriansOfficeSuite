#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <variant>
#include <vector>
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include "BriansDBDriver.hpp"
#include "SlideDeck.hpp"
#include "MailEngine.hpp"

#if __has_include(<SDL2/SDL.h>)
  #include <SDL2/SDL.h>
  #define BOS_HAS_SDL2 1
#elif __has_include(<SDL.h>)
  #include <SDL.h>
  #define BOS_HAS_SDL2 1
#endif

#if __has_include(<imgui.h>)
  #include <imgui.h>
  #define BOS_HAS_IMGUI 1
#endif

namespace bos::ui {

enum class ActiveApp : uint8_t {
    Word   = 0,
    Sheets = 1,
    Slides = 2,
    Mail   = 3
};

struct DockPanel {
    std::string title;
    ActiveApp app{ActiveApp::Word};
    float x{0.0f};
    float y{0.0f};
    float width{640.0f};
    float height{480.0f};
    bool visible{true};
};

struct WorkspaceModels {
    bos::word::WordDocument* word_doc{nullptr};
    bos::sheets::ColumnStore* sheet_store{nullptr};
    bos::sheets::BriansDBDriver* sql_driver{nullptr};
    bos::slides::SlideDeckDocument* slide_deck{nullptr};
    bos::mail::MailStoreDocument* mail_store{nullptr};
};

class WorkspaceShell {
public:
    WorkspaceShell() {
        panels_ = {
            {"Ribbon Toolbar & Suite Switcher",        ActiveApp::Word,   0.0f,   0.0f, 1280.0f,  48.0f, true},
            {"BriansWord - PieceTable & LaTeX Editor", ActiveApp::Word,   0.0f,  48.0f, 1280.0f, 752.0f, true},
            {"BriansSheets - Formula Bar & Grid",      ActiveApp::Sheets, 0.0f,  48.0f, 1280.0f, 752.0f, false},
            {"BriansSlides - Vector & Mermaid Deck",   ActiveApp::Slides, 0.0f,  48.0f, 1280.0f, 752.0f, false},
            {"BriansMail - Inbox & Thread Viewer",     ActiveApp::Mail,   0.0f,  48.0f, 1280.0f, 752.0f, false}
        };
        std::snprintf(formula_bar_buf_.data(), formula_bar_buf_.size(),
                      "=SQL(\"SELECT alloy, density FROM materials WHERE density > 4.0\", \"materials.bdb\")");
    }

    void bind_models(WorkspaceModels models) noexcept { models_ = models; }

    void switch_workspace(ActiveApp target) {
        active_app_ = target;
        for (size_t i = 1; i < panels_.size(); ++i) {
            panels_[i].visible = (panels_[i].app == target);
        }
    }

    [[nodiscard]] ActiveApp active_workspace() const noexcept { return active_app_; }
    [[nodiscard]] const std::vector<DockPanel>& panels() const noexcept { return panels_; }

    void render_imgui_panels() {
#if defined(BOS_HAS_IMGUI)
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("BriansOfficeSuite Workspace", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_MenuBar);

        if (ImGui::BeginMenuBar()) {
            if (ImGui::Selectable("BriansWord", active_app_ == ActiveApp::Word, 0, ImVec2(130, 0))) {
                switch_workspace(ActiveApp::Word);
            }
            if (ImGui::Selectable("BriansSheets", active_app_ == ActiveApp::Sheets, 0, ImVec2(140, 0))) {
                switch_workspace(ActiveApp::Sheets);
            }
            if (ImGui::Selectable("BriansSlides", active_app_ == ActiveApp::Slides, 0, ImVec2(140, 0))) {
                switch_workspace(ActiveApp::Slides);
            }
            if (ImGui::Selectable("BriansMail", active_app_ == ActiveApp::Mail, 0, ImVec2(130, 0))) {
                switch_workspace(ActiveApp::Mail);
            }
            ImGui::EndMenuBar();
        }

        if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            ImGui::TextUnformatted("fx:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-120.0f);
            ImGui::InputText("##FormulaBar", formula_bar_buf_.data(), formula_bar_buf_.size());
            ImGui::SameLine();
            if (ImGui::Button("Run SQL", ImVec2(100, 0)) && models_.sql_driver) {
                bos::sheets::SpillRegion spill{};
                models_.sql_driver->evaluate_formula_cell(*models_.sheet_store, 0, 0, formula_bar_buf_.data(), spill);
            }

            if (ImGui::BeginTable("SheetGrid", 8, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
                for (int r = 0; r < 16; ++r) {
                    ImGui::TableNextRow();
                    for (int c = 0; c < 8; ++c) {
                        ImGui::TableSetColumnIndex(c);
                        auto val = models_.sheet_store->get_cell(static_cast<uint32_t>(c), static_cast<size_t>(r));
                        if (std::holds_alternative<double>(val)) {
                            ImGui::Text("%.4g", std::get<double>(val));
                        } else if (std::holds_alternative<std::string>(val)) {
                            ImGui::TextUnformatted(std::get<std::string>(val).c_str());
                        } else {
                            ImGui::TextUnformatted("");
                        }
                    }
                }
                ImGui::EndTable();
            }
        } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            ImGui::Columns(2, "MailSplit");
            auto hits = models_.mail_store->search("");
            for (size_t i = 0; i < hits.size(); ++i) {
                if (ImGui::Selectable(hits[i]->subject.c_str(), selected_mail_idx_ == i)) {
                    selected_mail_idx_ = i;
                }
            }
            ImGui::NextColumn();
            if (selected_mail_idx_ < hits.size()) {
                ImGui::Text("From: %s", hits[selected_mail_idx_]->from.c_str());
                ImGui::Text("Subject: %s", hits[selected_mail_idx_]->subject.c_str());
                ImGui::Separator();
                ImGui::TextWrapped("%s", hits[selected_mail_idx_]->body_plain.c_str());
            }
            ImGui::Columns(1);
        } else if (active_app_ == ActiveApp::Word && models_.word_doc) {
            std::string body = models_.word_doc->buffer().str();
            ImGui::TextWrapped("%s", body.c_str());
        } else if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            ImGui::Text("Total Slides: %zu", models_.slide_deck->slides().size());
        }

        ImGui::End();
#endif
    }

    int run_interactive_gpu_loop(bool launch_window) {
        if (!launch_window) return 0;

#if defined(BOS_HAS_SDL2)
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
            return 1;
        }

        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "metal");
        SDL_Window* window = SDL_CreateWindow(
            "BriansOfficeSuite v0.4.0 [Word | Sheets | Slides | Mail]",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            1280, 800,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
        );

        if (!window) {
            SDL_Quit();
            return 1;
        }

        SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        bool running = true;
        SDL_Event event;

        while (running) {
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) running = false;
                if (event.type == SDL_KEYDOWN) {
                    switch (event.key.keysym.sym) {
                        case SDLK_1: switch_workspace(ActiveApp::Word); break;
                        case SDLK_2: switch_workspace(ActiveApp::Sheets); break;
                        case SDLK_3: switch_workspace(ActiveApp::Slides); break;
                        case SDLK_4: switch_workspace(ActiveApp::Mail); break;
                        case SDLK_ESCAPE: running = false; break;
                        default: break;
                    }
                }
            }

            render_imgui_panels();

            if (renderer) {
                switch (active_app_) {
                    case ActiveApp::Word:   SDL_SetRenderDrawColor(renderer, 18, 24, 38, 255); break;
                    case ActiveApp::Sheets: SDL_SetRenderDrawColor(renderer, 16, 36, 28, 255); break;
                    case ActiveApp::Slides: SDL_SetRenderDrawColor(renderer, 36, 20, 38, 255); break;
                    case ActiveApp::Mail:   SDL_SetRenderDrawColor(renderer, 34, 28, 18, 255); break;
                }
                SDL_RenderClear(renderer);
                SDL_RenderPresent(renderer);
            }
        }

        if (renderer) SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
#else
        std::cout << "[GPU Shell] SDL2 headers not linked; running in headless verification mode.\n";
        return 0;
#endif
    }

private:
    ActiveApp active_app_{ActiveApp::Word};
    std::vector<DockPanel> panels_;
    WorkspaceModels models_{};
    std::array<char, 512> formula_bar_buf_{};
    size_t selected_mail_idx_{0};
};

} // namespace bos::ui
