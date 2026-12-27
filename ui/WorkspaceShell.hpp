#pragma once
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#if __has_include(<SDL2/SDL.h>)
  #include <SDL2/SDL.h>
  #define BOS_HAS_SDL2 1
#elif __has_include(<SDL.h>)
  #include <SDL.h>
  #define BOS_HAS_SDL2 1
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

class WorkspaceShell {
public:
    WorkspaceShell() {
        panels_ = {
            {"BriansWord - PieceTable & LaTeX Editor", ActiveApp::Word,   0.0f,   40.0f, 1280.0f, 760.0f, true},
            {"BriansSheets - SIMD + BriansDB SQL",     ActiveApp::Sheets, 0.0f,   40.0f, 1280.0f, 760.0f, false},
            {"BriansSlides - Vector & Mermaid Deck",   ActiveApp::Slides, 0.0f,   40.0f, 1280.0f, 760.0f, false},
            {"BriansMail - Encrypted Local Mail",      ActiveApp::Mail,   0.0f,   40.0f, 1280.0f, 760.0f, false}
        };
    }

    void switch_workspace(ActiveApp target) {
        active_app_ = target;
        for (auto& p : panels_) {
            p.visible = (p.app == target);
        }
    }

    [[nodiscard]] ActiveApp active_workspace() const noexcept { return active_app_; }
    [[nodiscard]] const std::vector<DockPanel>& panels() const noexcept { return panels_; }

    // Launches native SDL2/Metal/Vulkan window when SDL2 is installed and --gui is passed
    int run_interactive_gpu_loop(bool launch_window) {
        if (!launch_window) return 0;

#if defined(BOS_HAS_SDL2)
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
            return 1;
        }

        // Prefer Metal on macOS, Vulkan/OpenGL on Linux
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "metal");
        SDL_Window* window = SDL_CreateWindow(
            "BriansOfficeSuite v0.3.0 [Word | Sheets | Slides | Mail]",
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

            if (renderer) {
                // Distinct GPU clear tint per active suite workspace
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
};

} // namespace bos::ui
