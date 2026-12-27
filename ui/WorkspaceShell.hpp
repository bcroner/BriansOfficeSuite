#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include "DependencyGraph.hpp"
#include "BriansDBDriver.hpp"
#include "SlideDeck.hpp"
#include "MermaidLayout.hpp"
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
    bos::sheets::DependencyGraph* dep_graph{nullptr};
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
        formula_bar_buf_.fill('\0');
    }

    void bind_models(WorkspaceModels models) noexcept {
        models_ = models;
        sync_formula_bar_from_selection();
    }

    void switch_workspace(ActiveApp target) {
        active_app_ = target;
        for (size_t i = 1; i < panels_.size(); ++i) {
            panels_[i].visible = (panels_[i].app == target);
        }
    }

    [[nodiscard]] ActiveApp active_workspace() const noexcept { return active_app_; }
    [[nodiscard]] const std::vector<DockPanel>& panels() const noexcept { return panels_; }

    // Selects a spreadsheet cell (e.g., col 0, row 5 -> "A6") and loads its raw formula or value into the formula bar
    void select_sheet_cell(uint32_t col, size_t row) {
        selected_col_ = col;
        selected_row_ = row;
        sync_formula_bar_from_selection();
    }

    [[nodiscard]] std::string selected_cell_label() const {
        std::string col_str;
        uint32_t c = selected_col_ + 1;
        while (c > 0) {
            uint32_t rem = (c - 1) % 26;
            col_str.insert(col_str.begin(), static_cast<char>('A' + rem));
            c = (c - 1) / 26;
        }
        return col_str + std::to_string(selected_row_ + 1);
    }

    // Commits the current formula bar text into the selected cell and triggers topological DependencyGraph recalculation
    bool commit_formula_bar(std::string_view input) {
        if (!models_.sheet_store) return false;

        const size_t copy_len = std::min(input.size(), formula_bar_buf_.size() - 1);
        std::copy_n(input.data(), copy_len, formula_bar_buf_.data());
        formula_bar_buf_[copy_len] = '\0';

        std::string text(input);
        if (text.empty()) {
            if (models_.dep_graph) {
                models_.dep_graph->remove_formula(selected_col_, selected_row_);
                models_.sheet_store->clear_cell(selected_col_, selected_row_);
                models_.dep_graph->propagate_from({selected_col_, selected_row_}, *models_.sheet_store, models_.sql_driver);
            } else {
                models_.sheet_store->clear_cell(selected_col_, selected_row_);
            }
            raw_formulas_.erase(pack_coord(selected_col_, selected_row_));
            return true;
        }

        if (text.front() == '=') {
            raw_formulas_[pack_coord(selected_col_, selected_row_)] = text;
            if (models_.dep_graph) {
                return models_.dep_graph->set_formula(
                    *models_.sheet_store, selected_col_, selected_row_, text, models_.sql_driver
                );
            }
            return bos::sheets::FormulaEvaluator::evaluate_into_cell(
                *models_.sheet_store, selected_col_, selected_row_, text, models_.sql_driver
            );
        }

        // Literal numeric or string input
        raw_formulas_.erase(pack_coord(selected_col_, selected_row_));
        char* end_ptr = nullptr;
        const double num = std::strtod(text.c_str(), &end_ptr);
        if (end_ptr != text.c_str() && *end_ptr == '\0') {
            if (models_.dep_graph) {
                models_.dep_graph->update_number_and_recalculate(
                    *models_.sheet_store, selected_col_, selected_row_, num, models_.sql_driver
                );
            } else {
                models_.sheet_store->set_number(selected_col_, selected_row_, num);
            }
        } else {
            if (models_.dep_graph) {
                models_.dep_graph->remove_formula(selected_col_, selected_row_);
            }
            models_.sheet_store->set_string(selected_col_, selected_row_, std::move(text));
            if (models_.dep_graph) {
                models_.dep_graph->propagate_from({selected_col_, selected_row_}, *models_.sheet_store, models_.sql_driver);
            }
        }
        return true;
    }

    [[nodiscard]] std::vector<bos::slides::VectorDiagramScene> build_active_slide_diagrams() const {
        std::vector<bos::slides::VectorDiagramScene> scenes;
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return scenes;

        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[idx];
        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                scenes.push_back(bos::slides::MermaidLayoutEngine::layout_flowchart(el.content, el.position));
            }
        }
        return scenes;
    }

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
            const std::string cell_ref = selected_cell_label();
            ImGui::Text("[%s] fx:", cell_ref.c_str());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-120.0f);
            const bool enter_pressed = ImGui::InputText(
                "##FormulaBar", formula_bar_buf_.data(), formula_bar_buf_.size(),
                ImGuiInputTextFlags_EnterReturnsTrue
            );
            ImGui::SameLine();
            if (ImGui::Button("Apply", ImVec2(100, 0)) || enter_pressed) {
                commit_formula_bar(formula_bar_buf_.data());
            }

            if (ImGui::BeginTable("SheetGrid", 9, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 36.0f);
                const char* col_headers[8] = {"A", "B", "C", "D", "E", "F", "G", "H"};
                for (int c = 0; c < 8; ++c) ImGui::TableSetupColumn(col_headers[c]);
                ImGui::TableHeadersRow();

                for (int r = 0; r < 16; ++r) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("%d", r + 1);

                    for (int c = 0; c < 8; ++c) {
                        ImGui::TableSetColumnIndex(c + 1);
                        const uint32_t ucol = static_cast<uint32_t>(c);
                        const size_t urow = static_cast<size_t>(r);
                        const bool is_selected = (selected_col_ == ucol && selected_row_ == urow);

                        char cell_text[128] = "";
                        auto val = models_.sheet_store->get_cell(ucol, urow);
                        if (std::holds_alternative<double>(val)) {
                            std::snprintf(cell_text, sizeof(cell_text), "%.6g", std::get<double>(val));
                        } else if (std::holds_alternative<std::string>(val)) {
                            std::snprintf(cell_text, sizeof(cell_text), "%s", std::get<std::string>(val).c_str());
                        }

                        char cell_id[32];
                        std::snprintf(cell_id, sizeof(cell_id), "%s##cell_%d_%d", cell_text, r, c);
                        if (ImGui::Selectable(cell_id, is_selected)) {
                            select_sheet_cell(ucol, urow);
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
            ImGui::Text("Slide %zu / %zu", active_slide_idx_ + 1, models_.slide_deck->slides().size());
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
            "BriansOfficeSuite v0.8.2 [Word | Sheets | Slides | Mail]",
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
                        case SDLK_RIGHT:
                            if (models_.slide_deck && active_slide_idx_ + 1 < models_.slide_deck->slides().size()) {
                                ++active_slide_idx_;
                            }
                            break;
                        case SDLK_LEFT:
                            if (active_slide_idx_ > 0) --active_slide_idx_;
                            break;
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

                if (active_app_ == ActiveApp::Slides) {
                    render_slide_gpu_primitives(renderer);
                }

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
    [[nodiscard]] static uint64_t pack_coord(uint32_t col, size_t row) noexcept {
        return (static_cast<uint64_t>(col) << 32) ^ static_cast<uint64_t>(row);
    }

    void sync_formula_bar_from_selection() {
        formula_bar_buf_.fill('\0');
        const uint64_t key = pack_coord(selected_col_, selected_row_);
        auto fit = raw_formulas_.find(key);
        if (fit != raw_formulas_.end()) {
            const size_t n = std::min(fit->second.size(), formula_bar_buf_.size() - 1);
            std::copy_n(fit->second.data(), n, formula_bar_buf_.data());
            return;
        }
        if (!models_.sheet_store) return;
        auto val = models_.sheet_store->get_cell(selected_col_, selected_row_);
        if (std::holds_alternative<double>(val)) {
            std::snprintf(formula_bar_buf_.data(), formula_bar_buf_.size(), "%.10g", std::get<double>(val));
        } else if (std::holds_alternative<std::string>(val)) {
            const auto& s = std::get<std::string>(val);
            const size_t n = std::min(s.size(), formula_bar_buf_.size() - 1);
            std::copy_n(s.data(), n, formula_bar_buf_.data());
        }
    }

#if defined(BOS_HAS_SDL2)
    void render_slide_gpu_primitives(SDL_Renderer* renderer) const {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return;
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[idx];

        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::VectorRect || el.kind == bos::slides::ElementKind::TextBox) {
                SDL_FRect box{el.position.x, el.position.y, el.size.x, el.size.y};
                SDL_SetRenderDrawColor(renderer, 48, 62, 92, 255);
                SDL_RenderFillRectF(renderer, &box);
                SDL_SetRenderDrawColor(renderer, 110, 180, 255, 255);
                SDL_RenderDrawRectF(renderer, &box);
            }
        }

        const auto diagrams = build_active_slide_diagrams();
        for (const auto& scene : diagrams) {
            SDL_SetRenderDrawColor(renderer, 0, 229, 255, 255);
            for (const auto& edge : scene.edges) {
                SDL_RenderDrawLineF(renderer, edge.start_pt.x, edge.start_pt.y, edge.end_pt.x, edge.end_pt.y);

                const float dx = edge.end_pt.x - edge.start_pt.x;
                const float dy = edge.end_pt.y - edge.start_pt.y;
                const float len = std::hypot(dx, dy);
                if (len > 1.0f) {
                    const float ux = dx / len;
                    const float uy = dy / len;
                    const float arrow_sz = 9.0f;
                    const float left_x  = edge.end_pt.x - arrow_sz * (ux - 0.45f * uy);
                    const float left_y  = edge.end_pt.y - arrow_sz * (uy + 0.45f * ux);
                    const float right_x = edge.end_pt.x - arrow_sz * (ux + 0.45f * uy);
                    const float right_y = edge.end_pt.y - arrow_sz * (uy - 0.45f * ux);
                    SDL_RenderDrawLineF(renderer, edge.end_pt.x, edge.end_pt.y, left_x, left_y);
                    SDL_RenderDrawLineF(renderer, edge.end_pt.x, edge.end_pt.y, right_x, right_y);
                }
            }

            for (const auto& node : scene.nodes) {
                SDL_FRect rect{node.position.x, node.position.y, node.size.x, node.size.y};
                SDL_SetRenderDrawColor(renderer, 26, 44, 68, 255);
                SDL_RenderFillRectF(renderer, &rect);
                SDL_SetRenderDrawColor(renderer, 0, 229, 255, 255);
                SDL_RenderDrawRectF(renderer, &rect);
            }
        }
    }
#endif

    ActiveApp active_app_{ActiveApp::Word};
    std::vector<DockPanel> panels_;
    WorkspaceModels models_{};
    std::array<char, 512> formula_bar_buf_{};
    std::unordered_map<uint64_t, std::string> raw_formulas_;
    uint32_t selected_col_{0};
    size_t selected_row_{0};
    size_t selected_mail_idx_{0};
    size_t active_slide_idx_{0};
};

} // namespace bos::ui
