#pragma once

// The keyboard and mouse layout twoxy starts with, shared by the in-game F10 bar (settings_overlay.cpp) and the
// launcher's Controls tab (launcher/src/launcher_keys.cpp), so both reset to the same keys and name them the same.
//
// Aurora's keyboard drives a GameCube pad (third_party/aurora/lib/dolphin/pad/pad.cpp), which the runtime turns into
// a Wii Remote with a Nunchuk (wiimote_emu_input.cpp SampleInput): A and B as they are, X as 1, Y as 2, Start as +,
// Z as the Nunchuk's Z, L as its C, R as shaking the Remote (the spin), the left stick as its stick; the mouse is the
// pointer. The right stick and the analog triggers reach nothing in Super Mario Galaxy 2, so they stay unbound.
//
// Both arrays follow Aurora's own order (kUnboundKeys and kUnboundKeyAxes in pad.cpp): buttons A B X Y Start Z L R
// Up Down Left Right, axes LeftX+ LeftX- LeftY+ LeftY- RightX+ RightX- RightY+ RightY- TriggerL TriggerR. Values are
// SDL scancodes or Aurora's mouse codes (PAD_KEY_* in dolphin/pad.h, repeated here so the launcher needs no Aurora).

#include <array>

#include <SDL3/SDL_scancode.h>

namespace KeyboardPreset {

inline constexpr int kUnbound = -1;      // PAD_KEY_INVALID
inline constexpr int kMouseLeft = -2;    // PAD_KEY_MOUSE_LEFT
inline constexpr int kMouseMiddle = -3;  // PAD_KEY_MOUSE_MIDDLE
inline constexpr int kMouseRight = -4;   // PAD_KEY_MOUSE_RIGHT
inline constexpr int kMouseX1 = -5;      // PAD_KEY_MOUSE_X1
inline constexpr int kMouseX2 = -6;      // PAD_KEY_MOUSE_X2

inline constexpr int kButtonCount = 12;  // PAD_BUTTON_COUNT
inline constexpr int kAxisCount = 10;    // PAD_AXIS_COUNT

// What each pad button is in the game, in Aurora's order; nullptr: it reaches nothing.
inline constexpr std::array<const char *, kButtonCount> kButtonNames = {
    "A (jump)", "B (Star Bits)", "1", "2", "+ (pause)", "Z (crouch)", "C (camera)", "Shake (spin)",
    "D-pad up", "D-pad down", "D-pad left", "D-pad right",
};
inline constexpr std::array<const char *, kAxisCount> kAxisNames = {
    "Stick right", "Stick left", "Stick up", "Stick down", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

inline constexpr std::array<int, kButtonCount> kButtons = {
    SDL_SCANCODE_SPACE, kMouseLeft, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_RETURN, SDL_SCANCODE_LSHIFT,
    SDL_SCANCODE_C, kMouseRight, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
};
inline constexpr std::array<int, kAxisCount> kAxes = {
    SDL_SCANCODE_D, SDL_SCANCODE_A, SDL_SCANCODE_W, SDL_SCANCODE_S, kUnbound, kUnbound, kUnbound, kUnbound,
    kUnbound, kUnbound,
};

inline constexpr const char *kSummary = "WASD to move, Space to jump, right click to spin, mouse to aim and left click "
                                        "for Star Bits, Shift to crouch, C for the camera, Enter to pause.";

}   // namespace KeyboardPreset
