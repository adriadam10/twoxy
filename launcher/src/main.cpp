// twoxy-launcher's entry point: the window, ImGui on SDL3's renderer, and the main page, whose Play starts the game
// (WiiCompiled) as a child process: the launcher hides while it runs and comes back when it ends. launcher.cpp's own
// pages come in step by step (launcher/README.md), and this file is where its launcher_run() lands.
//
// Test hooks: TWOXY_LAUNCHER_SHOT=<frame> saves that frame as TWOXY_LAUNCHER_SHOT_OUT (default launcher.png) and quits;
// the user's input is ignored while it runs. TWOXY_LAUNCHER_PLAY=1 presses Play once; TWOXY_GAME_EXE picks the game;
// TWOXY_LAUNCHER_PAGE=settings opens that page, TWOXY_LAUNCHER_TAB=<n> its tab.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "launcher_backdrop.h"
#include "launcher_brand.h"
#include "launcher_cfg.h"
#include "launcher_mods_page.h"
#include "launcher_tool.h"
#include "launcher_settings.h"
#include "launcher_logo.h"
#include "launcher_proc.h"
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
    char game[PLAT_PATH_MAX] = "";   // WiiCompiled's path, empty when it is not found
    SDL_Process *running = nullptr;   // the game, while it runs
    char note[256] = "";              // the last game's end, when it was not a normal one
    enum { PAGE_MAIN, PAGE_SETTINGS, PAGE_MODS } page = PAGE_MAIN;
    ImFont *head = nullptr;
} L;

#ifdef _WIN32
constexpr const char *kGameName = "WiiCompiled.exe";
#else
constexpr const char *kGameName = "WiiCompiled";
#endif

// The game next to the launcher (a release), else the build tree's (build/launcher beside build/smg2/native);
// TWOXY_GAME_EXE first. Its own UserData is found from its folder (portable.txt), so nothing else is passed.
void find_game() {
    char path[PLAT_PATH_MAX];
    const char *env = getenv("TWOXY_GAME_EXE");
    const char *const candidates[] = {"%s/%s", "%s/../smg2/native/%s"};
    if (env && *env && plat_file_exists(env)) {
        snprintf(L.game, sizeof L.game, "%s", env);
    } else {
        for (const char *form : candidates) {
            snprintf(path, sizeof path, form, L.exe_dir, kGameName);
            if (plat_file_exists(path)) {
                snprintf(L.game, sizeof L.game, "%s", path);
                break;
            }
        }
    }
    rt_log("launcher: game %s", L.game[0] ? L.game : "not found");
}

void play() {
    const char *args[] = {L.game, nullptr};
    L.note[0] = 0;
    L.running = proc_spawn(args, false);
    if (!L.running) {
        snprintf(L.note, sizeof L.note, "The game did not start: %s", SDL_GetError());
        rt_log("launcher: %s", L.note);
        return;
    }
    rt_log("launcher: game started");
    SDL_HideWindow(L.win);
}

// While the game runs: its end brings the launcher back, with a note when it did not end normally.
void watch_game() {
    int code = 0;
    if (!L.running || !proc_wait(L.running, false, &code)) return;
    SDL_DestroyProcess(L.running);
    L.running = nullptr;
    rt_log("launcher: game ended, code %d", code);
    if (code != 0) snprintf(L.note, sizeof L.note, "The game closed with an error (code %d): see UserData/Logs.", code);
    SDL_ShowWindow(L.win);
    SDL_RaiseWindow(L.win);
}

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
    L.head = menu_look_font_at(44.0f * scale);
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
    ImGui::BeginDisabled(!L.game[0]);
    static bool play_test = getenv("TWOXY_LAUNCHER_PLAY") != nullptr;   // (test) once, as the button does
    if (ImGui::Button(menu_text(UI_LAUNCH_PLAY), ImVec2(320 * s, 72 * s)) || (play_test && L.game[0])) {
        play_test = false;
        play();
    }
    ImGui::EndDisabled();
    ImGui::PopStyleColor(3);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8 * s));
    if (ImGui::Button(menu_text(UI_LAUNCH_SETTINGS), ImVec2(320 * s, 56 * s))) L.page = Launcher::PAGE_SETTINGS;
    if (ImGui::Button(menu_text(UI_LAUNCH_MODS), ImVec2(320 * s, 56 * s))) L.page = Launcher::PAGE_MODS;
    if (!L.game[0]) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_WARN), "%s", menu_text(UI_LAUNCH_NO_GAME));
    if (L.note[0]) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_BAD), "%s", L.note);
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
    if (const char *e = getenv("TWOXY_LAUNCHER_PAGE"); e && !strcmp(e, "settings")) L.page = Launcher::PAGE_SETTINGS;
    if (const char *e = getenv("TWOXY_LAUNCHER_PAGE"); e && !strcmp(e, "mods")) L.page = Launcher::PAGE_MODS;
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
    tool_set_exe_dir(L.exe_dir);
    find_game();
    cfg_open(L.game);
    launcher_logo_renderer(L.ren);
    rt_log("launcher: start screen");
    bool quit = false;
    for (long frame = 1; !quit; frame++) {
        if (L.running) {   // hidden: no drawing, only the game's end
            watch_game();
            SDL_Event e;
            while (SDL_PollEvent(&e)) {}
            SDL_Delay(100);
            continue;
        }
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
        backdrop_draw(ImGui::GetBackgroundDrawList(), (float)pw, (float)ph, L.page == Launcher::PAGE_MAIN);
        if (L.page == Launcher::PAGE_SETTINGS) {
            if (settings_page((float)pw, (float)ph, L.scale, L.head)) L.page = Launcher::PAGE_MAIN;
        } else if (L.page == Launcher::PAGE_MODS) {
            if (mods_page((float)pw, (float)ph, L.scale, L.head, L.win, L.ren)) L.page = Launcher::PAGE_MAIN;
        } else {
            page_main((float)pw, (float)ph);
        }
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
