// launcher_import.h: import.py --mods <UserData>/Mods (--zip P | --folder P) [--variant V], whose last line is
// "done <name> ..." or "error <code> <detail>" (its header). The reader thread is mods_browse.cpp's, for one line kind.
#include "launcher_import.h"

#include <SDL3/SDL.h>

#include <mutex>

#include "launcher_cfg.h"
#include "launcher_mods.h"
#include "launcher_proc.h"
#include "launcher_tool.h"
#include "shim/rt_log.h"
#include "ui_text.h"

namespace {

std::mutex g_lock;
ImportState g_state;
SDL_Process *g_proc = nullptr;
std::string g_path;
bool g_archive = false;

void on_line(const std::string &line) {
    rt_log("import: %s", line.c_str());
    std::lock_guard<std::mutex> lock(g_lock);
    if (line.rfind("done ", 0) == 0) {
        const std::string rest = line.substr(5);
        // the name may hold spaces: it ends where " kind=" begins
        const size_t k = rest.rfind(" kind=");
        g_state.done = k == std::string::npos ? rest : rest.substr(0, k);
    } else if (line.rfind("error ", 0) == 0) {
        const std::string rest = line.substr(6);
        const size_t sp = rest.find(' ');
        g_state.code = rest.substr(0, sp);
        g_state.detail = sp == std::string::npos ? "" : rest.substr(sp + 1);
    }
}

int SDLCALL reader(void *) {
    SDL_IOStream *out = SDL_GetProcessOutput(g_proc);
    std::string line;
    char c;
    for (;;) {
        if (SDL_ReadIO(out, &c, 1) != 1) {   // the pipe does not block: no data yet is not the end
            if (SDL_GetIOStatus(out) != SDL_IO_STATUS_NOT_READY) break;
            SDL_Delay(20);
            continue;
        }
        if (c == '\r') continue;
        if (c != '\n') {
            line += c;
            continue;
        }
        on_line(line);
        line.clear();
    }
    int code = -1;
    proc_wait(g_proc, true, &code);
    SDL_DestroyProcess(g_proc);
    std::lock_guard<std::mutex> lock(g_lock);
    g_proc = nullptr;
    g_state.running = false;
    g_state.finished = code == 0 && !g_state.done.empty() ? 1 : -1;
    if (g_state.finished < 0 && g_state.code.empty()) g_state.code = "exit " + std::to_string(code);
    // a GameBanana download is only on its way in: once installed, it and what gamebanana.py wrote beside it go
    const std::filesystem::path got = std::filesystem::path(std::u8string(g_path.begin(), g_path.end()));
    if (g_state.finished > 0 && got.parent_path() == mods_dir() / ".downloads") {
        std::error_code ec;
        for (const char *side : {"", ".gamebanana.json", ".gamebanana.jpg", ".gamebanana.png", ".gamebanana.jpeg"})
            std::filesystem::remove(got.string() + side, ec);
    }
    return 0;
}

}   // namespace

void import_start(const std::string &path, bool is_archive, const std::string &variant) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_state.running) return;
    g_state = ImportState{};
    g_path = path, g_archive = is_archive;
    std::string python, script;
    if (!tool_find("mod/import.py", python, script)) {
        g_state.finished = -1, g_state.code = "tools", g_state.detail = menu_format(UI_ERR_TOOL, "tools/mod/import.py");
        return;
    }
    const std::string mods = RuntimeConfigFile::PathToUtf8(mods_dir());
    const char *args[12] = {python.c_str(), "-I", script.c_str(), "--mods", mods.c_str(),
                            is_archive ? "--zip" : "--folder", path.c_str()};
    int n = 7;
    if (!variant.empty()) args[n++] = "--variant", args[n++] = variant.c_str();
    args[n] = nullptr;
    g_proc = proc_spawn(args, true);
    if (!g_proc) {
        g_state.finished = -1, g_state.code = "spawn", g_state.detail = SDL_GetError();
        return;
    }
    g_state.running = true;
    rt_log("launcher: installing %s", path.c_str());
    SDL_DetachThread(SDL_CreateThread(reader, "mods-import", nullptr));
}

ImportState import_state() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_state;
}

void import_clear() {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_state.running) g_state = ImportState{};
}

const std::string &import_last_path() { return g_path; }
bool import_last_is_archive() { return g_archive; }
