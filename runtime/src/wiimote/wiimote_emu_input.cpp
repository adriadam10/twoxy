// wiimote_emu_input.cpp - the PC's input as the emulated Remote's buttons and Nunchuk, and held presses (ctl press).
#include "wiimote_emu.h"
#include "wiimote_emu_remote.h"

#include "glyphs.h"
#include "keyboard_preset.h"

#include <dolphin/pad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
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
    bool shake = false;
    Clock::time_point until{};
};
std::vector<Held> g_held;

struct Name {
    const char* name;
    uint16_t button;
    uint8_t nunchuk;
    bool shake;
};
constexpr std::array<Name, 14> kNames = {{
    {"A", kA, 0, false}, {"B", kB, 0, false}, {"1", kOne, 0, false}, {"2", kTwo, 0, false},
    {"PLUS", kPlus, 0, false}, {"MINUS", kMinus, 0, false}, {"HOME", kHome, 0, false}, {"UP", kUp, 0, false},
    {"DOWN", kDown, 0, false}, {"LEFT", kLeft, 0, false}, {"RIGHT", kRight, 0, false},
    {"C", 0, kNunchukC, false}, {"Z", 0, kNunchukZ, false}, {"SHAKE", 0, 0, true},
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
        input.shake |= h.shake;
    }
    return input;
}

// The keyboard and the first gamepad as a Remote with a Nunchuk. Aurora's PAD port 1 carries the keyboard when it is
// on, and then ignores the gamepad (lib/dolphin/pad/adapter.cpp PortInputs::for_port); the keyboard's GameCube pad
// goes through the same button map as Aurora's own WPAD (lib/revolution/wpad/wpad.cpp remote_buttons), with R as
// Shake (keyboard_preset.h). The gamepad is read apart, through the player's mapping (wiimote_emu_bindings.cpp), so
// both work at once; PAD port 1 is not read when it carries the gamepad, which the mapping already covers.
// TWOXY_KEYBOARD=1 (a test run's): the keyboard on port 1 with the starting keys for this run, whatever the player's
// keyboard file says, and without writing it (the F10 bar's switch saves; this does not).
void KeyboardForRun() {
    const char* env = std::getenv("TWOXY_KEYBOARD");
    if (env == nullptr || *env != '1') return;
    static const PADButton kOrder[KeyboardPreset::kButtonCount] = {
        PAD_BUTTON_A, PAD_BUTTON_B, PAD_BUTTON_X, PAD_BUTTON_Y, PAD_BUTTON_START, PAD_TRIGGER_Z,
        PAD_TRIGGER_L, PAD_TRIGGER_R, PAD_BUTTON_UP, PAD_BUTTON_DOWN, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT,
    };
    PADSetKeyboardActive(0, TRUE);
    for (int i = 0; i < KeyboardPreset::kButtonCount; ++i) PADSetKeyButtonBinding(0, {KeyboardPreset::kButtons[i], kOrder[i]});
    for (int i = 0; i < KeyboardPreset::kAxisCount; ++i) {
        const int key = KeyboardPreset::kAxes[i];
        PADSetKeyAxisBinding(0, {key, static_cast<PADAxis>(i), static_cast<s16>(key == KeyboardPreset::kUnbound ? 0 : 1)});
    }
}

void SampleInput() {
    static const bool ready = PADInit() != 0 && (KeyboardForRun(), true);
    if (!ready) return;
    PADStatus pads[PAD_CHANMAX]{};
    PADRead(pads);
    const PADStatus& pad = pads[0];
    u32 keyCount = 0;
    const bool keyboard = PADGetKeyButtonBindings(0, &keyCount) != nullptr;   // null unless the keyboard is on
    Input input;
    if (keyboard && pad.err == PAD_ERR_NONE) {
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
        if (pad.button & PAD_TRIGGER_R) input.shake = true;
        input.stickX = pad.stickX / 127.f;
        input.stickY = pad.stickY / 127.f;
        // a key or mouse button down, or the stick's keys: the button icons follow the keyboard
        if (pad.button != 0 || pad.extButton != 0 || pad.stickX > 64 || pad.stickX < -64 || pad.stickY > 64 ||
            pad.stickY < -64) {
            Glyphs::NoteKeyboard();
        }
    }
    ReadGamepad(input);
    SampleMousePointer();
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_sampled = input;
}

bool Press(const std::string& name, uint32_t frames) {
    for (const Name& n : kNames) {
        if (name == n.name) {
            std::lock_guard<std::mutex> lock(g_inputMutex);
            g_held.push_back({n.button, n.nunchuk, n.shake, Clock::now() + kFrame * std::max<uint32_t>(frames, 1)});
            return true;
        }
    }
    return false;
}

} // namespace WiimoteEmu
