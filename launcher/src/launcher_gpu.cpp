// launcher_gpu.h. The game's lines are "gpu\t<api>\t<type>\t<device>\t<driver>"; anything else it writes (Dawn's
// warnings) is skipped.
#include "launcher_gpu.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <sstream>

#include "launcher_proc.h"
#include "shim/rt_log.h"

namespace {

std::string g_exe;
std::vector<GpuApi> g_report;          // written by the thread before g_done, read by ImGui's thread after it
std::atomic<bool> g_done{false};
const std::vector<GpuApi> kNone;

std::vector<GpuApi> parse(const std::string &out) {
    std::vector<GpuApi> r;
    std::istringstream lines(out);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("gpu\t", 0) != 0) continue;
        std::vector<std::string> f;
        std::istringstream cols(line);
        for (std::string c; std::getline(cols, c, '\t');) f.push_back(c);
        if (f.size() < 3) continue;
        f.resize(5);
        r.push_back({f[1], f[2], f[3], f[4]});
    }
    return r;
}

int ask(void *) {
    const char *args[] = {g_exe.c_str(), "--gpu-report", nullptr};
    std::vector<GpuApi> r;
    if (const char *fake = getenv("TWOXY_LAUNCHER_GPU_REPORT")) {   // (test) the game's answer from a file
        size_t size = 0;
        if (char *data = static_cast<char *>(SDL_LoadFile(fake, &size))) {
            r = parse(std::string(data, size));
            SDL_free(data);
        }
    } else if (SDL_Process *p = proc_spawn(args, true)) {
        size_t size = 0;
        int code = -1;
        if (char *data = static_cast<char *>(proc_read(p, &size, &code))) {
            r = parse(std::string(data, size));
            SDL_free(data);
        }
        SDL_DestroyProcess(p);
        if (r.empty()) rt_log("launcher: gpu report: no answer from the game (exit %d)", code);
    } else {
        rt_log("launcher: gpu report: could not start the game: %s", SDL_GetError());
    }
    for (const GpuApi &g : r)
        rt_log("launcher: gpu report: %s: %s%s%s (%s)", g.api.c_str(), g.type.c_str(), g.device.empty() ? "" : ", ",
               g.device.c_str(), g.driver.c_str());
    g_report = std::move(r);
    g_done.store(true, std::memory_order_release);
    return 0;
}

} // namespace

void gpu_start(const char *game_exe) {
    if (!game_exe || !game_exe[0]) return;
    g_exe = game_exe;
    if (SDL_Thread *t = SDL_CreateThread(ask, "gpu report", nullptr)) SDL_DetachThread(t);
}

const std::vector<GpuApi> &gpu_report() {
    return g_done.load(std::memory_order_acquire) ? g_report : kNone;
}

bool gpu_usable(const GpuApi &g) { return g.type != "none" && g.type != "CPU"; }

bool gpu_bad() {
    if (!g_done.load(std::memory_order_acquire) || g_report.empty()) return false;
    for (const GpuApi &g : g_report)
        if (gpu_usable(g)) return false;
    return true;
}
