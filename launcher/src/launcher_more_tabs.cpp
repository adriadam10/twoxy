// The Advanced and Hacks tabs of the Settings page (launcher_more_tabs.h). Advanced: the [video] keys the game's F10
// bar has under graphics and debugging, texture packs and dumps, and the logs, system info and reset. Hacks: the
// [hacks] keys (runtime_config.h hackSpeed, hackStage) that game_clock.cpp and game/stage_jump.cpp read at start, the
// same as TWOXY_SPEED and TWOXY_STAGE of the test runs. Each default shown is the one the game uses for an absent key.
#include "launcher_more_tabs.h"

#include <SDL3/SDL.h>

#include <stdio.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "launcher_cfg.h"
#include "app_icon.h"
#include "launcher_gpu.h"
#include "launcher_shortcut.h"
#include "launcher_steam.h"
#include "shim/rt_log.h"
#include "launcher_look.h"
#include "launcher_rows.h"

#ifndef TWOXY_LAUNCHER_COMMIT
#define TWOXY_LAUNCHER_COMMIT "dev"
#endif

namespace {

void note(const char *text) {
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x * 0.95f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_DIM), "%s", text);
    ImGui::PopTextWrapPos();
}

// The graphics APIs this build of the game accepts (runtime_config.h IsSupportedGraphicsApi), "auto" first.
void graphics_api(const RuntimeUserConfig &c) {
#if defined(_WIN32)
    static const Option kApi[] = {{nullptr, "\"auto\"", UI_ADV_AUTO}, {"Direct3D 12", "\"d3d12\""}, {"Vulkan", "\"vulkan\""}};
    static const char *const kValue[] = {"auto", "d3d12", "vulkan"};
#elif defined(__APPLE__)
    static const Option kApi[] = {{nullptr, "\"auto\"", UI_ADV_AUTO}, {"Metal", "\"metal\""}};
    static const char *const kValue[] = {"auto", "metal"};
#else
    static const Option kApi[] = {{nullptr, "\"auto\"", UI_ADV_AUTO}, {"Vulkan", "\"vulkan\""}};
    static const char *const kValue[] = {"auto", "vulkan"};
#endif
    constexpr int count = sizeof kApi / sizeof *kApi;
    const std::string api = c.graphicsApi.value_or("auto");
    int current = -1;
    for (int i = 0; i < count; i++)
        if (api == kValue[i]) current = i;
    choice(menu_text(UI_ADV_API), "video", "graphics_api", kApi, count, current, nullptr, menu_text(UI_ADV_API_DESC));
}

// The graphics card the game takes with each API (launcher_gpu.h), one line each, in the right half; "..." until the
// game has answered, nothing when it could not be asked.
void gpu_row() {
    const std::vector<GpuApi> &report = gpu_report();
    label(menu_text(UI_ADV_GPU), menu_text(UI_ADV_GPU_DESC));
    const float x = ImGui::GetWindowContentRegionMax().x * 0.45f;
    if (report.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_DIM), "...");
        return;
    }
    for (size_t i = 0; i < report.size(); i++) {
        const GpuApi &g = report[i];
        if (i) ImGui::SetCursorPosX(x);
        const char *api = g.api == "vulkan" ? "Vulkan" : g.api == "d3d12" ? "Direct3D 12" : g.api == "metal" ? "Metal"
                                                                                                          : g.api.c_str();
        if (g.type == "none")
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_WARN), "%s: %s", api, menu_text(UI_ADV_GPU_NONE));
        else
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(gpu_usable(g) ? LOOK_TEXT : LOOK_WARN), "%s: %s (%s)", api,
                               g.device.c_str(), g.driver.c_str());
    }
}

// What a bug report needs to start with, as plain text for the clipboard.
std::string system_info() {
    char text[1024];
    const char *driver = SDL_GetCurrentVideoDriver();
    snprintf(text, sizeof text,
             "twoxy launcher %s\nOS: %s\nSDL: %d.%d.%d, video %s\nCPU cores: %d, RAM: %d MiB\nUser data: %s\n",
             TWOXY_LAUNCHER_COMMIT, SDL_GetPlatform(), SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION, driver ? driver : "?",
             SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM(), RuntimeConfigFile::PathToUtf8(cfg_user_dir()).c_str());
    std::string out = text;
    for (const GpuApi &g : gpu_report())   // the game's own answer (launcher_gpu.h)
        out += "GPU (" + g.api + "): " + (g.type == "none" ? "none, " + g.driver : g.device + ", " + g.driver) + "\n";
    return out;
}

// The shortcut's target: the AppImage when the launcher runs from one ($APPIMAGE, set by its runtime: the copy inside
// needs the AppImage's libraries), else the launcher itself.
std::filesystem::path launcher_exe() {
    if (const char *a = getenv("APPIMAGE"); a && *a) return RuntimeConfigFile::PathFromUtf8(a);
    const char *base = SDL_GetBasePath();
#ifdef _WIN32
    return RuntimeConfigFile::PathFromUtf8(base ? base : "") / "twoxy-launcher.exe";
#else
    return RuntimeConfigFile::PathFromUtf8(base ? base : "") / "twoxy-launcher";
#endif
}

// The logo as a PNG where Linux's icon lookups find it (hicolor's 256 px apps), for the shortcut's Icon; empty when it
// could not be written.
std::filesystem::path icon_png() {
#ifdef _WIN32
    return {};
#else
    const char *home = getenv("HOME");
    if (!home) return {};
    const std::filesystem::path p = std::filesystem::path(home) / ".local/share/icons/hicolor/256x256/apps/twoxy.png";
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    SDL_Surface *s = SvgSurface(kAppLogoSvg, 256);
    const bool ok = s && SDL_SavePNG(s, p.c_str());
    SDL_DestroySurface(s);
    return ok ? p : std::filesystem::path();
#endif
}

// A desktop shortcut to the launcher (launcher_shortcut.h), with its result under the button.
void shortcuts() {
    static std::string result;
    heading(menu_text(UI_ADV_SHORTCUTS));
    label(menu_text(UI_LAUNCH_SHORTCUT));
    static const bool test = getenv("TWOXY_LAUNCHER_SHORTCUT") != nullptr;   // (test) once, as the button does
    static bool tested = false;
    if (ImGui::Button(menu_text(UI_LAUNCH_SHORTCUT_MAKE)) || (test && !tested)) {
        tested = true;
        std::string made;
        const bool ok = desktop_shortcut("Super Mario Galaxy 2 (twoxy)", launcher_exe(), icon_png(), made);
        char text[1200];
        if (ok) snprintf(text, sizeof text, menu_text(UI_LAUNCH_SHORTCUT_DONE), made.c_str());
        else snprintf(text, sizeof text, "%s", menu_text(UI_LAUNCH_SHORTCUT_FAILED));
        result = text;
        rt_log("launcher: desktop shortcut %s", ok ? made.c_str() : "failed");
    }
    if (!result.empty()) note(result.c_str());

    // Add to Steam (launcher_steam.h), with its result under the button
    label("Steam", menu_text(UI_TOOLS_STEAM_NOTE));   // a brand name: nothing to translate
    static const bool steam_test = getenv("TWOXY_LAUNCHER_STEAM") != nullptr;   // (test) once, as the button does
    static bool steam_tested = false;
    const SteamState st = steam_state();
    ImGui::BeginDisabled(st.running);
    if (ImGui::Button(menu_text(UI_TOOLS_STEAM)) || (steam_test && !steam_tested)) {
        steam_tested = true;
        steam_add(launcher_exe());
    }
    ImGui::EndDisabled();
    if (st.finished > 0 && st.updated < st.profiles)
        note(menu_format(st.steam_running ? UI_TOOLS_STEAM_PARTIAL_RESTART : UI_TOOLS_STEAM_PARTIAL, st.updated,
                         st.profiles).c_str());
    else if (st.finished > 0)
        note(menu_text(st.steam_running ? UI_TOOLS_STEAM_RESTART : UI_TOOLS_STEAM_DONE));
    else if (st.finished < 0 && st.code == "nosteam")
        note(menu_text(UI_TOOLS_STEAM_NONE));
    else if (st.finished < 0)
        note((st.code + ": " + st.detail).c_str());
}

bool g_reset_ask = false;

void diagnostics(const RuntimeUserConfig &c) {
    heading(menu_text(UI_ADV_DIAGNOSTICS));
    toggle(menu_text(UI_ADV_DEBUG_OVERLAY), "video", "debug_overlay", c.debugOverlay.value_or(false),
           menu_text(UI_ADV_DEBUG_OVERLAY_DESC));
    if (ImGui::Button(menu_text(UI_ADV_OPEN_LOGS))) {
        const std::filesystem::path logs = cfg_user_dir() / "Logs";   // main.cpp GetDefaultRuntimeLogDirectory
        std::error_code ec;
        std::filesystem::create_directories(logs, ec);
        SDL_OpenURL(("file://" + RuntimeConfigFile::PathToUtf8(logs)).c_str());
    }
    ImGui::SameLine();
    static double copied_at = -10;
    if (ImGui::Button(menu_text(UI_ADV_COPY_INFO))) {
        SDL_SetClipboardText(system_info().c_str());
        copied_at = ImGui::GetTime();
    }
    if (ImGui::GetTime() - copied_at < 2) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_DIM), "%s", menu_text(UI_ADV_COPIED));
    }
    ImGui::SameLine();
    if (ImGui::Button(menu_text(UI_ADV_RESET))) g_reset_ask = true;
    if (g_reset_ask) ImGui::OpenPopup("##reset");
    if (ImGui::BeginPopupModal("##reset", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::TextUnformatted(menu_text(UI_ADV_RESET_ASK));
        if (ImGui::Button(menu_text(UI_ADV_RESET))) {
            cfg_reset();
            g_reset_ask = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(menu_text(UI_CANCEL)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            g_reset_ask = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// The disc's galaxies (StageData/<name>Galaxy with its Scenario archive), read once per disc folder.
const std::vector<std::string> &galaxies(const std::string &dvd_root) {
    static std::string read_for;
    static std::vector<std::string> list;
    if (dvd_root == read_for) return list;
    read_for = dvd_root;
    list.clear();
    const std::filesystem::path stages = RuntimeConfigFile::PathFromUtf8(dvd_root) / "files" / "StageData";
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(stages, ec)) {
        const std::string name = RuntimeConfigFile::PathToUtf8(entry.path().filename());
        if (name.size() > 6 && name.ends_with("Galaxy") &&
            std::filesystem::is_regular_file(entry.path() / (name + "Scenario.arc"), ec))
            list.push_back(name);
    }
    std::sort(list.begin(), list.end());
    return list;
}

}   // namespace

void tab_advanced(const RuntimeUserConfig &c) {
    heading(menu_text(UI_ADV_GRAPHICS));
    graphics_api(c);
    gpu_row();
    toggle(menu_text(UI_ADV_GX_WORKER), "video", "gx_worker", c.gxWorker.value_or(true),
           menu_text(UI_ADV_GX_WORKER_DESC));
    toggle(menu_text(UI_ADV_SKIP_PIPELINES), "video", "skip_unready_pipelines", c.skipUnreadyPipelines.value_or(true),
           menu_text(UI_ADV_SKIP_PIPELINES_DESC));
    toggle(menu_text(UI_ADV_COPY_FILTER), "video", "disable_copy_filter", c.disableCopyFilter.value_or(true),
           menu_text(UI_ADV_COPY_FILTER_DESC));
    toggle(menu_text(UI_ADV_LATE_TICK), "video", "late_tick_start", c.lateTickStart.value_or(false),
           menu_text(UI_ADV_LATE_TICK_DESC));
#if defined(_WIN32)   // the display's vblank grid comes from DWM: elsewhere the option does nothing (settings_overlay)
    toggle(menu_text(UI_ADV_VBLANK), "video", "vblank_paced_presents", c.vblankPacedPresents.value_or(false),
           menu_text(UI_ADV_VBLANK_DESC));
#endif
    heading(menu_text(UI_ADV_TEXTURES));
    toggle(menu_text(UI_ADV_TEX_REPLACE), "video", "texture_replacements", c.textureReplacements.value_or(false),
           menu_text(UI_ADV_TEX_REPLACE_DESC));
    toggle(menu_text(UI_ADV_TEX_DUMP), "video", "texture_dumps", c.textureDumps.value_or(false),
           menu_text(UI_ADV_TEX_DUMP_DESC));
    shortcuts();
    diagnostics(c);
}

void tab_hacks(const RuntimeUserConfig &c) {
    note(menu_text(UI_HACK_NOTE));
    heading(menu_text(UI_HACK_TURBO));
    int_slider(menu_text(UI_HACK_SPEED), "hacks", "speed", std::clamp(c.hackSpeed.value_or(1), 1, 16), 1, 16, "x%d",
               menu_text(UI_HACK_SPEED_DESC));

    heading(menu_text(UI_HACK_STAGE));
    const std::string stage = c.hackStage.value_or("");
    const size_t colon = stage.find(':');
    const std::string galaxy = stage.substr(0, colon);
    const int scenario = colon == std::string::npos ? 0 : atoi(stage.c_str() + colon + 1);
    const auto write = [](const std::string &name, int n) {
        cfg_write("hacks", "stage",
                  RuntimeConfigFile::FormatString(name.empty() || n <= 0 ? name : name + ":" + std::to_string(n)));
    };
    label(menu_text(UI_HACK_GALAXY), menu_text(UI_HACK_GALAXY_DESC));
    if (ImGui::BeginCombo("##galaxy", galaxy.empty() ? menu_text(UI_SET_OFF) : galaxy.c_str())) {
        if (ImGui::Selectable(menu_text(UI_SET_OFF), galaxy.empty())) write("", 0);
        for (const std::string &name : galaxies(c.dvdRoot.value_or("")))
            if (ImGui::Selectable(name.c_str(), name == galaxy)) write(name, scenario);
        ImGui::EndCombo();
    }
    if (galaxy.empty()) return;
    label(menu_text(UI_HACK_MISSION));
    char shown[32];
    snprintf(shown, sizeof shown, "%d", scenario);
    if (ImGui::BeginCombo("##mission", scenario <= 0 ? menu_text(UI_HACK_STAR_SELECT) : shown)) {
        if (ImGui::Selectable(menu_text(UI_HACK_STAR_SELECT), scenario <= 0)) write(galaxy, 0);
        for (int n = 1; n <= 7; n++) {
            snprintf(shown, sizeof shown, "%d", n);
            if (ImGui::Selectable(shown, n == scenario)) write(galaxy, n);
        }
        ImGui::EndCombo();
    }
}
