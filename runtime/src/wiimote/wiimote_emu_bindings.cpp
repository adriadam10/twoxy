// wiimote_emu_bindings.cpp - the player's gamepad as the emulated Remote and Nunchuk: one Dolphin-style expression
// per control (remote_mapping.h), read once from Config.toml's [controller] section, with the defaults where the
// player set nothing, evaluated over the gamepad Aurora puts on PAD port 1 (InputBindings::ReadGamepadInput).
#include "wiimote_emu_remote.h"

#include "glyphs.h"
#include "input_bindings.h"
#include "input_expr.h"
#include "remote_mapping.h"
#include "runtime_config.h"
#include "runtime_log.h"

#include <SDL3/SDL_gamepad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace WiimoteEmu::detail {
namespace {

using RemoteMapping::Kind;
using RemoteMapping::kControls;

// The Remote or Nunchuk bit of each control, in kControls' order; 0 for Shake and the stick.
constexpr std::array<uint16_t, kControls.size()> kBits = {
    kA, kB, kOne, kTwo, kMinus, kPlus, kHome, kUp, kDown, kLeft, kRight, 0, kNunchukC, kNunchukZ, 0, 0, 0, 0,
};
static_assert(kControls[kControls.size() - 5].kind != Kind::Stick && kControls[kControls.size() - 4].kind == Kind::Stick,
              "the stick's four controls close kControls: up, down, left, right");

std::array<InputExpr::Expression, kControls.size()> Load() {
    std::array<InputExpr::Expression, kControls.size()> exprs;
    const auto& saved = RuntimeConfigFile::Get().controllerExpressions;
    for (size_t i = 0; i < kControls.size(); ++i) {
        const auto it = saved.find(kControls[i].configKey);
        const std::string text = it == saved.end() ? kControls[i].defaultExpr : it->second;
        std::string error;
        if (!text.empty() && !InputExpr::Expression::Parse(text, exprs[i], error)) {
            RT_LOG(RT_TAG_CONFIG) << "Wii Remote mapping " << kControls[i].dolphinName << " \"" << text
                                  << "\": " << error << "; left unbound" << std::endl;
        }
    }
    return exprs;
}

} // namespace

void ReadGamepad(Input& input) {
    static const auto exprs = Load();
    if (InputBindings::InputBlocked()) return;   // the F10 overlay has the gamepad
    SDL_Gamepad* gamepad = InputBindings::GamepadForPort(0);
    static SDL_Gamepad* last = nullptr;
    if (gamepad != last) {   // plugged in, removed or another one on port 1: which one drives the Remote
        last = gamepad;
        RT_LOGF(RT_TAG_HLE, "Wii Remote (emulated): driven by gamepad %s\n",
                gamepad ? SDL_GetGamepadName(gamepad) : "(none)");
    }
    if (gamepad == nullptr) return;
    const InputExpr::InputSource source = [gamepad](const std::string& name) {
        return InputBindings::ReadGamepadInput(gamepad, name);
    };
    std::array<double, 4> stick{};   // up, down, left, right
    bool used = false;               // anything pressed or pushed: the button icons follow this gamepad
    for (size_t i = 0; i < kControls.size(); ++i) {
        if (exprs[i].Empty()) continue;
        const double value = exprs[i].Evaluate(source);
        const bool on = value > InputExpr::kConditionThreshold;
        used |= on;
        switch (kControls[i].kind) {
        case Kind::Button:
            if (on) input.buttons |= kBits[i];
            break;
        case Kind::Nunchuk:
            if (on) input.nunchukButtons |= static_cast<uint8_t>(kBits[i]);
            break;
        case Kind::Shake:
            input.shake |= on;
            break;
        case Kind::Stick: {
            const size_t dir = i - (kControls.size() - 4);
            stick[dir] = std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0;
            break;
        }
        }
    }
    const auto lean = [](float current, double v) {
        return std::abs(v) > std::abs(current) ? static_cast<float>(v) : current;
    };
    if (used) Glyphs::NoteGamepad(gamepad);
    input.stickX = lean(input.stickX, stick[3] - stick[2]);
    input.stickY = lean(input.stickY, stick[0] - stick[1]);
}

} // namespace WiimoteEmu::detail
