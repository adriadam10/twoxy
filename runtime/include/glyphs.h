#pragma once

// The game's button icons for the device in use (glyphs.cpp): the textures of glyph_icons.h, recognised as the game
// sets them up and replaced in Aurora by their redrawn copies, again whenever the device or its bindings change.

#include <cstdint>

struct SDL_Gamepad;

namespace Glyphs {

// GXInitTexObj's texture (host pointer to its texels as the game has them): one of the icon textures is kept and
// replaced. GX worker.
void OnTexObj(const void* texels, uint32_t width, uint32_t height, uint32_t format);

// Once per frame on the GX worker: redraws and replaces the textures seen so far when the icons to draw change.
void Tick();

// The player just used the keyboard (or mouse buttons), or this gamepad. Input thread.
void NoteKeyboard();
void NoteGamepad(SDL_Gamepad* gamepad);

}   // namespace Glyphs
