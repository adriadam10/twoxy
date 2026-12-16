// wiimote_emu_input.cpp - the PC's input as the emulated Remote's buttons and Nunchuk, and held presses (ctl press).
#include "wiimote_emu.h"
#include "wiimote_emu_remote.h"

#include <dolphin/pad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>
#include <utility>
#include <vector>

namespace WiimoteEmu {
namespace {

using namespace detail;

constexpr auto kFrame = std::chrono::microseconds(16667);

std::mutex g_inputMutex;
Input g_sampled;

struct Held {
    uint16_t buttons = 0;
    uint8_t nunchukButtons = 0;
    Clock::time_point until{};
};
std::vector<Held> g_held;

struct Name {
    const char* name;
    uint16_t button;
    uint8_t nunchuk;
};
constexpr std::array<Name, 13> kNames = {{
    {"A", kA, 0}, {"B", kB, 0}, {"1", kOne, 0}, {"2", kTwo, 0}, {"PLUS", kPlus, 0}, {"MINUS", kMinus, 0},
    {"HOME", kHome, 0}, {"UP", kUp, 0}, {"DOWN", kDown, 0}, {"LEFT", kLeft, 0}, {"RIGHT", kRight, 0},
    {"C", 0, kNunchukC}, {"Z", 0, kNunchukZ},
}};

} // namespace

Input detail::CurrentInput() {
    std::lock_guard<std::mutex> lock(g_inputMutex);
    Input input = g_sampled;
    const auto now = Clock::now();
    std::erase_if(g_held, [now](const Held& h) { return h.until <= now; });
    for (const Held& h : g_held) {
        input.buttons |= h.buttons;
        input.nunchukButtons |= h.nunchukButtons;
    }
    return input;
}

// The GameCube pad that Aurora assembles from the keyboard and the first gamepad, as a Remote with a Nunchuk:
// the same button map as Aurora's own WPAD (lib/revolution/wpad/wpad.cpp remote_buttons), the left stick as the
// Nunchuk's. The Dolphin-style mapping of each Remote control comes with step 3 of entrada/remote-emulado.
void SampleInput() {
    static const bool ready = PADInit() != 0;
    if (!ready) return;
    PADStatus pads[PAD_CHANMAX]{};
    PADRead(pads);
    const PADStatus& pad = pads[0];
    Input input;
    if (pad.err == PAD_ERR_NONE) {
        const std::pair<uint32_t, uint16_t> map[] = {
            {PAD_BUTTON_A, kA}, {PAD_BUTTON_B, kB}, {PAD_BUTTON_X, kOne}, {PAD_BUTTON_Y, kTwo},
            {PAD_BUTTON_START, kPlus}, {PAD_BUTTON_UP, kUp}, {PAD_BUTTON_DOWN, kDown},
            {PAD_BUTTON_LEFT, kLeft}, {PAD_BUTTON_RIGHT, kRight},
        };
        for (auto [from, to] : map) {
            if (pad.button & from) input.buttons |= to;
        }
        if (pad.extButton & PAD_BUTTON_BACK) input.buttons |= kMinus;
        if (pad.extButton & PAD_BUTTON_GUIDE) input.buttons |= kHome;
        if (pad.button & PAD_TRIGGER_Z) input.nunchukButtons |= kNunchukZ;
        if (pad.button & PAD_TRIGGER_L) input.nunchukButtons |= kNunchukC;
        input.stickX = pad.stickX / 127.f;
        input.stickY = pad.stickY / 127.f;
    }
    SampleMousePointer();
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_sampled = input;
}

bool Press(const std::string& name, uint32_t frames) {
    for (const Name& n : kNames) {
        if (name == n.name) {
            std::lock_guard<std::mutex> lock(g_inputMutex);
            g_held.push_back({n.button, n.nunchuk, Clock::now() + kFrame * std::max<uint32_t>(frames, 1)});
            return true;
        }
    }
    return false;
}

} // namespace WiimoteEmu
