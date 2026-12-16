// wiimote_emu_pointer.cpp - where the emulated Remote of slot 1 aims and what its IR camera sees: the sensor bar as
// two dots where Point() aims (ctl point, TWOXY_POINT) or the mouse is over the game's window, without Dolphin's 3D
// camera model.
#include "wiimote_emu.h"
#include "wiimote_emu_remote.h"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

#include "runtime_log.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace WiimoteEmu {
namespace {

// Where the Remote of slot 1 aims, in screen fractions (-1..1, +x right, +y down); off: the camera sees nothing.
struct Pointer {
    bool on = false;
    float x = 0;
    float y = 0;
};

std::mutex g_pointerMutex;
Pointer g_pointer = [] {
    Pointer p;
    if (const char* value = std::getenv("TWOXY_POINT"); value && *value) {
        p.on = std::sscanf(value, "%f,%f", &p.x, &p.y) == 2;
    }
    return p;
}();

// The camera's view of the sensor bar for a pointer: two dots (IRObject, 1024x768), or none. Fitted on SMG2's file
// select cursor (point1, 16/12/2026): the dots at the camera's centre put the cursor at (0, +0.56) of the screen
// (the game expects the bar above the TV); the cursor moves against the dots horizontally and with them
// vertically, 1.5 and 1.05 times as far (point2). The dot gap is a Remote about 2 m from the bar.
struct IrDots {
    bool seen = false;
    uint16_t x[2] = {};
    uint16_t y = 0;
};

IrDots DotsFor(const Pointer& p) {
    constexpr float kSpanX = 233, kSpanY = 248, kCentreY = 245, kGap = 180;
    IrDots d;
    if (!p.on) return d;
    const float cx = 512 - p.x * kSpanX;
    const float cy = kCentreY + p.y * kSpanY;
    d.seen = true;
    d.x[0] = static_cast<uint16_t>(std::clamp(cx - kGap / 2, 0.f, 1023.f));
    d.x[1] = static_cast<uint16_t>(std::clamp(cx + kGap / 2, 0.f, 1023.f));
    d.y = static_cast<uint16_t>(std::clamp(cy, 0.f, 767.f));
    return d;
}

// IR bytes of a data report (Camera.cpp CameraLogic::Update): basic mode (10 bytes, IRBasic pairs) or extended (12
// bytes, IRExtended with a dot size); 0xFF is "no point". Full mode (interleaved 0x3E/0x3F) keeps none.
void WriteIr(uint8_t* out, size_t len, const IrDots& dots) {
    std::fill_n(out, len, 0xFF);
    if (!dots.seen) return;
    if (len == 10) {
        const uint16_t x1 = dots.x[0], x2 = dots.x[1], y = dots.y;
        out[0] = static_cast<uint8_t>(x1);
        out[1] = static_cast<uint8_t>(y);
        out[2] = static_cast<uint8_t>((x2 >> 8) | ((y >> 8) << 2) | ((x1 >> 8) << 4) | ((y >> 8) << 6));
        out[3] = static_cast<uint8_t>(x2);
        out[4] = static_cast<uint8_t>(y);
    } else if (len == 12) {
        constexpr uint8_t kSize = 3;
        for (int i = 0; i < 2; ++i) {
            out[i * 3] = static_cast<uint8_t>(dots.x[i]);
            out[i * 3 + 1] = static_cast<uint8_t>(dots.y);
            out[i * 3 + 2] = static_cast<uint8_t>(kSize | ((dots.x[i] >> 8) << 4) | ((dots.y >> 8) << 6));
        }
    }
}

} // namespace

// The mouse aims the Remote while it moves over the game's window, as Dolphin's default IR binding (Cursor): its
// place in the window as screen fractions. A still mouse leaves the pointer alone, so ctl point and TWOXY_POINT
// hold until it moves; with no window (headless) nothing happens.
void detail::SampleMousePointer() {
    SDL_Window* window = SDL_GetMouseFocus();
    int width = 0, height = 0;
    if (!window || !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0) return;
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    static float lastX = -1, lastY = -1;
    if (x == lastX && y == lastY) return;
    lastX = x;
    lastY = y;
    Point(true, x / static_cast<float>(width) * 2 - 1, y / static_cast<float>(height) * 2 - 1);
}

void detail::MovePointer(double x, double y, bool recenter) {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point last = Clock::now();
    const Clock::time_point now = Clock::now();
    const double secs = std::min(std::chrono::duration<double>(now - last).count(), 0.1);   // a stall is not a jump
    last = now;
    static bool moving = false;   // the log says where the stick left the pointer, once per push
    if (!recenter && x == 0 && y == 0) {
        if (moving) {
            moving = false;
            std::lock_guard<std::mutex> lock(g_pointerMutex);
            RT_LOGF(RT_TAG_HLE, "Wii Remote (emulated): gamepad left the pointer at %.2f, %.2f\n", g_pointer.x,
                    g_pointer.y);
        }
        return;
    }
    moving = true;
    constexpr double kStepPerSec = 0.01 * 200;   // Dolphin's Cursor::STEP_PER_SEC
    std::lock_guard<std::mutex> lock(g_pointerMutex);
    if (recenter || !g_pointer.on) g_pointer = {true, 0, 0};
    if (!recenter) {
        g_pointer.x = std::clamp(g_pointer.x + static_cast<float>(x * kStepPerSec * secs), -1.f, 1.f);
        g_pointer.y = std::clamp(g_pointer.y + static_cast<float>(y * kStepPerSec * secs), -1.f, 1.f);
    }
}

void detail::WritePointerIr(uint8_t* out, size_t len) {
    Pointer pointer;
    {
        std::lock_guard<std::mutex> lock(g_pointerMutex);
        pointer = g_pointer;
    }
    WriteIr(out, len, DotsFor(pointer));
}

void Point(bool on, float x, float y) {
    std::lock_guard<std::mutex> lock(g_pointerMutex);
    g_pointer = {on, std::clamp(x, -1.f, 1.f), std::clamp(y, -1.f, 1.f)};
}

} // namespace WiimoteEmu
