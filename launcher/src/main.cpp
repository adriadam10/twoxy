// twoxy-launcher's entry point: the window, ImGui on SDL3's renderer, and the main page (Play). For now the page is
// empty and Play does nothing; launcher.cpp's own pages come in step by step (launcher/README.md), and this file is
// where its launcher_run() lands.
//
// Test hook: TWOXY_LAUNCHER_SHOT=<frame> saves that frame as TWOXY_LAUNCHER_SHOT_OUT (default launcher.png) and quits;
// the user's input is ignored while it runs.
#include <SDL3/SDL.h>
#include <stdlib.h>

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "launcher_backdrop.h"
#include "launcher_brand.h"
#include "launcher_logo.h"
#include "launcher_look.h"
#include "launcher_renderer.h"
#include "menu_look.h"
#include "shim/launcher_plat.h"
#include "shim/launcher_text.h"
#include "shim/rt_log.h"

namespace {

struct Launcher {
    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    ImGuiStyle base_style;
    float scale = 0;
    ImFont *big = nullptr;
    ImFont *item = nullptr;
    long shot_at = 0;
    char exe_dir[PLAT_PATH_MAX] = ".";
} L;

bool open_window() {
    SDL_SetHint(SDL_HINT_APP_ID, "twoxy");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        rt_log("launcher: SDL video init failed: %s", SDL_GetError());
        return false;
    }
    float ds = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (!(ds > 0)) ds = 1;
    // 1280 x 720 at the display's scale, at most 90 % of its usable area, still 16:9 (mkw-recomp #633). Hidden until
    // its first frame is drawn: shown at once, it is black while the first frame is made.
    int w = (int)(1280 * ds), h = (int)(720 * ds);
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) && usable.w > 0 && usable.h > 0) {
        float fit = SDL_min(0.9f * usable.w / w, 0.9f * usable.h / h);
        if (fit < 1) w = (int)(w * fit), h = (int)(h * fit);
    }
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    L.win = SDL_CreateWindow(menu_text(UI_LAUNCH_TITLE), w, h, flags);
    L.ren = L.win ? launcher_create_renderer(L.win) : nullptr;
    if (!L.ren) {
        rt_log("launcher: no window: %s", SDL_GetError());
        return false;
    }
    rt_log("launcher: SDL video %s, renderer %s", SDL_GetCurrentVideoDriver(), SDL_GetRendererName(L.ren));
    SDL_SetRenderVSync(L.ren, 1);
    SDL_SetWindowMinimumSize(L.win, SDL_min((int)(960 * ds), w), SDL_min((int)(540 * ds), h));
    return true;
}

void restyle(float scale) {
    if (scale == L.scale && !menu_look_fonts_stale()) return;
    ImGui::GetStyle() = L.base_style;
    ImGui::GetStyle().ScaleAllSizes(scale);
    menu_look_fonts(scale);
    L.big = menu_look_font_at(60.0f * scale);
    L.item = menu_look_font_at(30.0f * scale);
    ImGui_ImplSDLRenderer3_DestroyFontsTexture();
    ImGui_ImplSDLRenderer3_CreateFontsTexture();
    L.scale = scale;
}

// The main page: the logo, the game's name and Play, in the left column as launcher.cpp's page_main lays them out.
void page_main(float w, float h) {
    const float s = L.scale, pad = 64 * s;
    launcher_logo(ImGui::GetForegroundDrawList(), ImVec2(pad, pad), 96 * s);
    ImGui::SetNextWindowPos(ImVec2(pad, pad + 128 * s));
    ImGui::SetNextWindowSize(ImVec2(w * 0.4f, h - pad * 2 - 128 * s));
    ImGui::Begin("main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(L.big);
    ImGui::TextUnformatted(menu_text(UI_LAUNCH_TITLE));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 24 * s));
    ImGui::PushFont(L.item);
    ImGui::PushStyleColor(ImGuiCol_Button, LOOK_ACCENT);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, LOOK_ACCENT_HOT);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, LOOK_ACCENT_DOWN);
    if (ImGui::Button(menu_text(UI_LAUNCH_PLAY), ImVec2(320 * s, 72 * s)))
        rt_log("launcher: Play (not wired yet: it starts WiiCompiled from step 3d)");
    ImGui::PopStyleColor(3);
    ImGui::PopFont();
    ImGui::End();
}

void save_shot() {
    SDL_Surface *px = SDL_RenderReadPixels(L.ren, nullptr);
    const char *out = getenv("TWOXY_LAUNCHER_SHOT_OUT");
    if (!out || !*out) out = "launcher.png";
    const bool ok = px && SDL_SavePNG(px, out);
    rt_log("launcher: shot %s %s", out, ok ? "saved" : SDL_GetError());
    SDL_DestroySurface(px);
}

}   // namespace

int main(int, char **) {
    plat_exe_dir(L.exe_dir, sizeof L.exe_dir);
    if (const char *e = getenv("TWOXY_LAUNCHER_SHOT")) L.shot_at = atol(e);
    if (!open_window()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "twoxy", "The launcher's window cannot open.", nullptr);
        return 1;
    }
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    launcher_look_style(L.base_style);
    ImGui_ImplSDL3_InitForSDLRenderer(L.win, L.ren);
    ImGui_ImplSDLRenderer3_Init(L.ren);
    backdrop_load(L.ren, L.exe_dir);
    launcher_logo_renderer(L.ren);
    rt_log("launcher: start screen");
    bool quit = false;
    for (long frame = 1; !quit; frame++) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) quit = true;
            if (L.shot_at) continue;
            // The mouse comes in window units, the interface is laid out in pixels (DisplaySize below).
            SDL_ConvertEventToRenderCoordinates(L.ren, &e);
            ImGui_ImplSDL3_ProcessEvent(&e);
        }
        int pw, ph;
        SDL_GetCurrentRenderOutputSize(L.ren, &pw, &ph);
        restyle(menu_look_scale((uint32_t)ph));
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        io.DisplaySize = ImVec2((float)pw, (float)ph);   // pixels: the style and fonts follow the height
        io.DisplayFramebufferScale = ImVec2(1, 1);
        ImGui::NewFrame();
        backdrop_draw(ImGui::GetBackgroundDrawList(), (float)pw, (float)ph, true);
        page_main((float)pw, (float)ph);
        ImGui::Render();
        SDL_SetRenderDrawColor(L.ren, 0, 0, 0, 255);
        SDL_RenderClear(L.ren);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), L.ren);
        if (L.shot_at && frame == L.shot_at) {
            save_shot();
            quit = true;
        }
        SDL_RenderPresent(L.ren);
        if (frame == 1) SDL_ShowWindow(L.win);
    }
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    launcher_brand_free();
    backdrop_free();
    SDL_DestroyRenderer(L.ren);
    SDL_DestroyWindow(L.win);
    SDL_Quit();
    return 0;
}
