// launcher_steam.h. The images go to UserData/steam-art/ (portrait 600x900, wide 920x430, hero 1920x620, logo and
// icon: steam.py's ART names), drawn on the launcher's night blue; steam.py's one line is "done <updated> <running>
// [<skipped>]" or "error <code> <detail>".
#include "launcher_steam.h"

#include <SDL3/SDL.h>

#include <mutex>
#include <sstream>

#include "app_icon.h"
#include "launcher_cfg.h"
#include "launcher_proc.h"
#include "launcher_tool.h"
#include "shim/rt_log.h"
#include "ui_text.h"

namespace {

std::mutex g_lock;
SteamState g_state;
constexpr int kArgs = 8;
std::string g_args[kArgs];

// A w x h picture: the launcher's night blue, lighter at the top (none: transparent), the logo of size logo at the
// centre (0: none).
bool draw(const std::filesystem::path &path, int w, int h, int logo, bool sky) {
    SDL_Surface *s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ABGR8888);
    if (!s) return false;
    if (sky) {
        for (int y = 0; y < h; y++) {
            const float t = static_cast<float>(y) / static_cast<float>(h > 1 ? h - 1 : 1);
            const SDL_Rect row{0, y, w, 1};
            SDL_FillSurfaceRect(s, &row, SDL_MapSurfaceRGBA(s, static_cast<Uint8>(30 - 15 * t), static_cast<Uint8>(40 - 22 * t),
                                                            static_cast<Uint8>(96 - 52 * t), 255));
        }
    }
    bool ok = true;
    if (logo > 0) {
        SDL_Surface *l = SvgSurface(kAppLogoSvg, logo);
        const SDL_Rect at{(w - logo) / 2, (h - logo) / 2, logo, logo};
        ok = l && SDL_SetSurfaceBlendMode(l, sky ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE) && SDL_BlitSurface(l, nullptr, s, &at);
        SDL_DestroySurface(l);
    }
    ok = ok && SDL_SavePNG(s, RuntimeConfigFile::PathToUtf8(path).c_str());
    SDL_DestroySurface(s);
    return ok;
}

bool draw_art(const std::filesystem::path &dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return draw(dir / "portrait.png", 600, 900, 360, true) && draw(dir / "wide.png", 920, 430, 300, true) &&
           draw(dir / "hero.png", 1920, 620, 0, true) && draw(dir / "logo.png", 400, 400, 400, false) &&
           draw(dir / "icon.png", 256, 256, 256, false);
}

void finish(const std::string &out, int code) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_state.running = false;
    std::istringstream lines(out);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream w(line);
        std::string kind;
        w >> kind;
        if (kind == "done") {
            int running = 0, skipped = 0;
            w >> g_state.updated >> running >> skipped;
            g_state.profiles = g_state.updated + skipped;
            g_state.steam_running = running != 0;
            g_state.finished = 1;
        } else if (kind == "error") {
            w >> g_state.code;
            std::getline(w, g_state.detail);
            if (!g_state.detail.empty() && g_state.detail.front() == ' ') g_state.detail.erase(0, 1);
            g_state.finished = -1;
        }
    }
    if (g_state.finished == 0) g_state.finished = -1, g_state.code = "exit", g_state.detail = std::to_string(code);
    rt_log("launcher: steam: %s", out.empty() ? "(no output)" : out.c_str());
}

int SDLCALL run(void *) {
    const char *args[kArgs + 1];
    for (int i = 0; i < kArgs; i++) args[i] = g_args[i].c_str();
    args[kArgs] = nullptr;
    std::string out;
    int code = -1;
    if (SDL_Process *p = proc_spawn(args, true)) {
        size_t size = 0;
        if (char *data = static_cast<char *>(proc_read(p, &size, &code))) {
            out.assign(data, size);
            SDL_free(data);
        }
        SDL_DestroyProcess(p);
    } else {
        out = std::string("error spawn ") + SDL_GetError();
    }
    finish(out, code);
    return 0;
}

} // namespace

void steam_add(const std::filesystem::path &exe) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_state.running) return;
    g_state = SteamState{};
    std::string python, script;
    if (!tool_find("steam/steam.py", python, script)) {
        g_state.finished = -1, g_state.code = "tools", g_state.detail = menu_format(UI_ERR_TOOL, "tools/steam/steam.py");
        return;
    }
    const std::filesystem::path art = cfg_user_dir() / "steam-art";
    if (!draw_art(art)) {
        g_state.finished = -1, g_state.code = "art", g_state.detail = SDL_GetError();
        return;
    }
    g_args[0] = python, g_args[1] = "-I", g_args[2] = script, g_args[3] = "add";
    g_args[4] = "--name=Super Mario Galaxy 2 (twoxy)", g_args[5] = "--exe=" + RuntimeConfigFile::PathToUtf8(exe);
    g_args[6] = "--dir=" + RuntimeConfigFile::PathToUtf8(exe.parent_path());
    g_args[7] = "--art=" + RuntimeConfigFile::PathToUtf8(art);
    g_state.running = true;
    rt_log("launcher: adding to Steam: %s", g_args[5].c_str());
    SDL_DetachThread(SDL_CreateThread(run, "steam-add", nullptr));
}

SteamState steam_state() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_state;
}
