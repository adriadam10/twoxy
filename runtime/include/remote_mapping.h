#pragma once

// The emulated Wii Remote and Nunchuk as the player's gamepad drives them: one Dolphin-style input expression per
// control (input_expr.h), shared by the runtime (wiimote_emu_bindings.cpp evaluates them) and the launcher's Controls
// tab (launcher/src/launcher_pad.cpp edits them), so both agree on the controls, their keys and their defaults.
//
// Each control is a [controller] key of Config.toml ("expr_remote_a = \"`Button X`\""); an absent key takes the
// default below, an empty one leaves the control unbound. The defaults are the map the Remote had before it was
// configurable (Aurora's standard layout seen through wiimote_emu_input.cpp), plus Shake on the west face button and
// the pointer on the right stick, relative like Dolphin's "Relative Input" (chosen with Adrià 16/12/2026: the stick
// moves it like a mouse and it stays where it was left; its click recentres it).
// The names are Dolphin's WiimoteNew.ini ones, so an imported Dolphin profile maps across. The input names inside
// the expressions are the ones InputBindings::ReadGamepadInput knows (input_bindings.cpp): "Button A" is the south
// face button, "Button X" the west one, and so on, whatever the gamepad prints on them.

#include <array>
#include <cstddef>
#include <cstdint>

#include <SDL3/SDL_gamepad.h>

namespace RemoteMapping {

enum class Kind : uint8_t { Button, Nunchuk, Shake, Stick, Pointer, Recenter };

struct Control {
    const char* dolphinName;   // as in WiimoteNew.ini
    const char* configKey;     // [controller] key in Config.toml
    const char* defaultExpr;
    Kind kind;
};

inline constexpr std::array<Control, 23> kControls = {{
    {"Buttons/A", "expr_remote_a", "`Button A`", Kind::Button},
    {"Buttons/B", "expr_remote_b", "`Button B`", Kind::Button},
    {"Buttons/1", "expr_remote_1", "`Shoulder L`", Kind::Button},
    {"Buttons/2", "expr_remote_2", "`Button Y`", Kind::Button},
    {"Buttons/-", "expr_remote_minus", "`Back`", Kind::Button},
    {"Buttons/+", "expr_remote_plus", "`Start`", Kind::Button},
    {"Buttons/Home", "expr_remote_home", "`Guide`", Kind::Button},
    {"D-Pad/Up", "expr_remote_up", "`Pad N`", Kind::Button},
    {"D-Pad/Down", "expr_remote_down", "`Pad S`", Kind::Button},
    {"D-Pad/Left", "expr_remote_left", "`Pad W`", Kind::Button},
    {"D-Pad/Right", "expr_remote_right", "`Pad E`", Kind::Button},
    {"Shake/X", "expr_remote_shake", "`Button X`", Kind::Shake},
    {"Nunchuk/Buttons/C", "expr_nunchuk_c", "`Trigger L`", Kind::Nunchuk},
    {"Nunchuk/Buttons/Z", "expr_nunchuk_z", "`Shoulder R`", Kind::Nunchuk},
    {"Nunchuk/Stick/Up", "expr_nunchuk_up", "`Left Y+`", Kind::Stick},
    {"Nunchuk/Stick/Down", "expr_nunchuk_down", "`Left Y-`", Kind::Stick},
    {"Nunchuk/Stick/Left", "expr_nunchuk_left", "`Left X-`", Kind::Stick},
    {"Nunchuk/Stick/Right", "expr_nunchuk_right", "`Left X+`", Kind::Stick},
    {"IR/Up", "expr_remote_ir_up", "`Right Y+`", Kind::Pointer},
    {"IR/Down", "expr_remote_ir_down", "`Right Y-`", Kind::Pointer},
    {"IR/Left", "expr_remote_ir_left", "`Right X-`", Kind::Pointer},
    {"IR/Right", "expr_remote_ir_right", "`Right X+`", Kind::Pointer},
    {"IR/Recenter", "expr_remote_ir_recenter", "`Thumb R`", Kind::Recenter},
}};

// Control i's place among the controls of its kind (the stick's and the pointer's: up, down, left, right).
constexpr size_t IndexInKind(size_t i) {
    size_t n = 0;
    for (size_t j = 0; j < i; ++j) n += kControls[j].kind == kControls[i].kind;
    return n;
}

// The gamepad inputs the launcher binds when the player presses one, by the names ReadGamepadInput reads them with:
// a button, or an axis pushed past half way (sign: the direction that counts; SDL's Y axes are positive downwards).
struct GamepadInput {
    const char* name;
    bool axis;
    int id;     // SDL_GamepadButton or SDL_GamepadAxis
    int sign;   // axes only
};

inline constexpr std::array<GamepadInput, 25> kGamepadInputs = {{
    {"Button A", false, SDL_GAMEPAD_BUTTON_SOUTH, 0},
    {"Button B", false, SDL_GAMEPAD_BUTTON_EAST, 0},
    {"Button X", false, SDL_GAMEPAD_BUTTON_WEST, 0},
    {"Button Y", false, SDL_GAMEPAD_BUTTON_NORTH, 0},
    {"Shoulder L", false, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0},
    {"Shoulder R", false, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 0},
    {"Thumb L", false, SDL_GAMEPAD_BUTTON_LEFT_STICK, 0},
    {"Thumb R", false, SDL_GAMEPAD_BUTTON_RIGHT_STICK, 0},
    {"Start", false, SDL_GAMEPAD_BUTTON_START, 0},
    {"Back", false, SDL_GAMEPAD_BUTTON_BACK, 0},
    {"Guide", false, SDL_GAMEPAD_BUTTON_GUIDE, 0},
    {"Pad N", false, SDL_GAMEPAD_BUTTON_DPAD_UP, 0},
    {"Pad S", false, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0},
    {"Pad W", false, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0},
    {"Pad E", false, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0},
    {"Trigger L", true, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1},
    {"Trigger R", true, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1},
    {"Left X-", true, SDL_GAMEPAD_AXIS_LEFTX, -1},
    {"Left X+", true, SDL_GAMEPAD_AXIS_LEFTX, 1},
    {"Left Y+", true, SDL_GAMEPAD_AXIS_LEFTY, -1},
    {"Left Y-", true, SDL_GAMEPAD_AXIS_LEFTY, 1},
    {"Right X-", true, SDL_GAMEPAD_AXIS_RIGHTX, -1},
    {"Right X+", true, SDL_GAMEPAD_AXIS_RIGHTX, 1},
    {"Right Y+", true, SDL_GAMEPAD_AXIS_RIGHTY, -1},
    {"Right Y-", true, SDL_GAMEPAD_AXIS_RIGHTY, 1},
}};

}   // namespace RemoteMapping
