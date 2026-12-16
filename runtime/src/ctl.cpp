// ctl.cpp - commands to a running game, and shots at fixed frames, for boot runs without a window.
//
// TWOXY_CTL=<fifo>: one command per line, answered by a "[ctl]" line of the log (tools/runner/ctl.py writes one and
// waits for its answer), so a screen is read where the run is instead of a new run to reach it again. The FIFO is
// made if missing. Ported from mkw-recomp's runtime/core/base/ctl.c (MIT, same author).
//   shot PATH            the next presented frame as PNG (Aurora's aurora_request_shot)
//   mem ADDR SIZE PATH   SIZE bytes of guest memory at ADDR (hex) to PATH
//   press BUTTON [N]     holds an emulated Wii Remote button for N frames (6): A B 1 2 PLUS MINUS HOME UP DOWN LEFT
//                        RIGHT, or the Nunchuk's C Z (wiimote_emu.cpp)
//   point X Y | point off  aims the emulated Remote at a screen point, -1..1 with +x right and +y down (wiimote_emu.cpp;
//                        TWOXY_POINT=X,Y aims it from the start)
//   speed N              the turbo speed from now on, 1..16 (game_clock.h; TWOXY_SPEED sets it at start)
//   frame                the GXCopyDisp count
//   exit                 the run ends now, its log flushed, exit code 0
// TWOXY_SHOT_DIR=<dir> with TWOXY_SHOT_EVERY=<n> (600): a shot every n GXCopyDisp, DIR/frame_NNNNNN.png, so a boot
// leaves its screens to compare with a reference (tools/imagen).
// TWOXY_PRESS=FRAME:BUTTON[:N],...: `press BUTTON N` when the GXCopyDisp count reaches FRAME, so a run's input lands
// on the same screen at any turbo speed and host load (a time in seconds does not: loads go at the host's pace).
// FRAME:POINT:X:Y aims the Remote there instead (`point X Y`), so a whole menu path fits in one variable.
#include "runtime_log.h"

#include <aurora/aurora.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "game_clock.h"
#include "guest_abi/memory_access.h"
#include "wiimote_emu.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

void RuntimeExitNow(int code);   // main.cpp

namespace {
std::atomic<uint32_t> g_copies{0};
std::string g_shotDir;
uint32_t g_shotEvery = 0;

struct FramePress {
    uint32_t frame;
    std::string button;   // "POINT": aim at x, y instead
    unsigned frames;
    float x = 0;
    float y = 0;
};
std::vector<FramePress> g_framePresses;   // TWOXY_PRESS, sorted by frame; read only by the GX thread after CtlInit
size_t g_nextFramePress = 0;

void ParseFramePresses(const char* spec) {
    std::string all(spec);
    size_t begin = 0;
    while (begin <= all.size()) {
        const size_t end = std::min(all.find(',', begin), all.size());
        const std::string item = all.substr(begin, end - begin);
        unsigned frame = 0;
        unsigned frames = 6;
        char button[16] = "";
        float x = 0, y = 0;
        if (std::sscanf(item.c_str(), "%u:POINT:%f:%f", &frame, &x, &y) == 3) {
            g_framePresses.push_back({frame, "POINT", 0, x, y});
        } else if (std::sscanf(item.c_str(), "%u:%15[^:]:%u", &frame, button, &frames) >= 2) {
            g_framePresses.push_back({frame, button, frames});
        } else if (!item.empty()) {
            RT_LOGF("ctl", "TWOXY_PRESS: %s is not FRAME:BUTTON[:N], skipped\n", item.c_str());
        }
        begin = end + 1;
    }
    std::stable_sort(g_framePresses.begin(), g_framePresses.end(),
                     [](const FramePress& a, const FramePress& b) { return a.frame < b.frame; });
}

void Run(char* line) {
    if (char* nl = std::strpbrk(line, "\r\n")) {
        *nl = 0;
    }
    char cmd[16];
    char arg[400] = "";
    if (std::sscanf(line, "%15s %399[^\n]", cmd, arg) < 1) {
        return;
    }
    const unsigned frame = g_copies.load(std::memory_order_relaxed);
    if (!std::strcmp(cmd, "shot") && *arg) {
        aurora_request_shot(arg);
        RT_LOGF("ctl", "shot %s queued at frame %u\n", arg, frame);
    } else if (!std::strcmp(cmd, "mem") && *arg) {
        unsigned long address = 0;
        unsigned long size = 0;
        char path[400];
        std::FILE* out = nullptr;
        if (std::sscanf(arg, "%lx %lx %399s", &address, &size, path) != 3 || !(out = std::fopen(path, "wb"))) {
            RT_LOGF("ctl", "mem %s: needs ADDR SIZE PATH (hex) and a writable path\n", arg);
            return;
        }
        for (unsigned long i = 0; i < size; ++i) {
            std::fputc(Memory::Read8(static_cast<uint32_t>(address + i)), out);
        }
        std::fclose(out);
        RT_LOGF("ctl", "mem 0x%08lX: %lu bytes to %s\n", address, size, path);
    } else if (!std::strcmp(cmd, "press") && *arg) {
        char button[16];
        unsigned frames = 6;
        if (std::sscanf(arg, "%15s %u", button, &frames) >= 1 && WiimoteEmu::Press(button, frames)) {
            RT_LOGF("ctl", "press %s for %u frames at frame %u\n", button, frames, frame);
        } else {
            RT_LOGF("ctl", "press %s: unknown button (A B 1 2 PLUS MINUS HOME UP DOWN LEFT RIGHT C Z)\n", arg);
        }
    } else if (!std::strcmp(cmd, "point") && *arg) {
        float x = 0, y = 0;
        if (!std::strcmp(arg, "off")) {
            WiimoteEmu::Point(false, 0, 0);
            RT_LOGF("ctl", "point off at frame %u\n", frame);
        } else if (std::sscanf(arg, "%f %f", &x, &y) == 2) {
            WiimoteEmu::Point(true, x, y);
            RT_LOGF("ctl", "point %.2f %.2f at frame %u\n", x, y, frame);
        } else {
            RT_LOGF("ctl", "point %s: needs X Y (-1..1) or off\n", arg);
        }
    } else if (!std::strcmp(cmd, "speed") && *arg) {
        const int speed = GameClock::SetSpeed(static_cast<int>(std::strtol(arg, nullptr, 10)));
        RT_LOGF("ctl", "speed x%d at frame %u\n", speed, frame);
    } else if (!std::strcmp(cmd, "frame")) {
        RT_LOGF("ctl", "frame %u\n", frame);
    } else if (!std::strcmp(cmd, "exit")) {
        RT_LOGF("ctl", "exit at frame %u\n", frame);
        RuntimeExitNow(0);
    } else {
        RT_LOGF("ctl", "unknown command: %s\n", line);
    }
}

#ifndef _WIN32
void Main(std::string path) {
    // Read and write: the FIFO never reaches end of file when a writer closes it, so fgets waits for the next one.
    std::FILE* f = std::fopen(path.c_str(), "r+");
    if (!f) {
        RT_LOGF("ctl", "cannot open %s (%s)\n", path.c_str(), std::strerror(errno));
        return;
    }
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        Run(line);
    }
    RT_LOGF("ctl", "%s closed\n", path.c_str());
}
#endif

} // namespace

// main.cpp, once Aurora is up: reads the variables above and starts the FIFO's reader.
void CtlInit() {
    if (const char* dir = std::getenv("TWOXY_SHOT_DIR"); dir && *dir) {
        g_shotDir = dir;
        const char* every = std::getenv("TWOXY_SHOT_EVERY");
        g_shotEvery = every && *every ? static_cast<uint32_t>(std::strtoul(every, nullptr, 10)) : 600;
        RT_LOGF("ctl", "a shot every %u frames to %s\n", g_shotEvery, g_shotDir.c_str());
    }
    if (const char* presses = std::getenv("TWOXY_PRESS"); presses && *presses) {
        ParseFramePresses(presses);
        RT_LOGF("ctl", "%zu presses at fixed frames\n", g_framePresses.size());
    }
    const char* path = std::getenv("TWOXY_CTL");
    if (!path || !*path) {
        return;
    }
#ifndef _WIN32
    struct stat st;
    if (stat(path, &st) ? mkfifo(path, 0600) != 0 : !S_ISFIFO(st.st_mode)) {
        RT_LOGF("ctl", "%s is not a FIFO and cannot be made one, off\n", path);
        return;
    }
    std::thread(Main, std::string(path)).detach();
    RT_LOGF("ctl", "reading commands from %s\n", path);
#else
    RT_LOGF("ctl", "TWOXY_CTL is not supported on Windows yet, off\n");
#endif
}

// Called by GXCopyDisp: counts presented frames and takes the periodic shot.
void CtlOnCopyDisp() {
    const uint32_t copy = g_copies.fetch_add(1, std::memory_order_relaxed) + 1;
    if (g_shotEvery != 0 && copy % g_shotEvery == 0) {
        char path[512];
        std::snprintf(path, sizeof path, "%s/frame_%06u.png", g_shotDir.c_str(), copy);
        aurora_request_shot(path);
    }
    while (g_nextFramePress < g_framePresses.size() && g_framePresses[g_nextFramePress].frame <= copy) {
        const FramePress& p = g_framePresses[g_nextFramePress++];
        if (p.button == "POINT") {
            WiimoteEmu::Point(true, p.x, p.y);
            RT_LOGF("ctl", "point %.2f %.2f at frame %u\n", p.x, p.y, copy);
        } else if (WiimoteEmu::Press(p.button, p.frames)) {
            RT_LOGF("ctl", "press %s for %u frames at frame %u\n", p.button.c_str(), p.frames, copy);
        } else {
            RT_LOGF("ctl", "TWOXY_PRESS: unknown button %s\n", p.button.c_str());
        }
    }
}
