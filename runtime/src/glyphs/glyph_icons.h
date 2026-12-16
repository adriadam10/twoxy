#pragma once

// The game's button icon textures and how each is redrawn for the player's device (glyph_icons.cpp), apart from the
// runtime (glyphs.cpp feeds it the bindings and hands the result to Aurora) so a preview can run it on the disc's
// files alone.
//
// Super Mario Galaxy 2 draws its button prompts as characters of LocalizeData/<language>/LayoutData/Font.arc's
// PictureFont.brfnt (the same file in the three languages): four 128x256 RGB5A3 sheets of 3x7 cells, 36x35 each and
// 37 apart. Three of the sheets hold Remote and Nunchuk buttons; a few layouts have their own A button
// (IconAButton.arc, DPDPointer.arc) and the spin's guidance shows a hand shaking the Remote (SpinGuidance.arc). Each
// is known by the XXH64 of its texels, the hash Aurora's texture replacements are keyed by. Which cell is which
// button comes from dumping the font with tools/assets/brfnt.py.

#include <cstdint>
#include <string>
#include <vector>

namespace GlyphIcons {

// Which icons: the game's own, or a device's.
enum class Style : uint8_t { Wii, Xbox, PlayStation, Nintendo, Keyboard };

// A gamepad input, by position (SDL's south/east/west/north), whatever its label.
enum class Pad : uint8_t {
    None, South, East, West, North, ShoulderL, ShoulderR, TriggerL, TriggerR, ThumbL, ThumbR, Start, Back, Guide,
    DpadUp, DpadDown, DpadLeft, DpadRight, StickL, StickR,
};

// What presses one Wii control: a key (its short label, or arrows), a mouse button, or a gamepad input.
struct Source {
    enum class Kind : uint8_t { None, Key, Mouse, Pad } kind = Kind::None;
    std::string label;   // Key: "Space", "W"... (empty with dirs)
    int dirs = 0;        // Key: GLYPH_UP... for arrow keys
    int mouse = 0;       // Mouse: 1 left, 2 middle, 3 right, 4/5 side
    Pad pad = Pad::None;
};

// The Wii controls the icons stand for.
enum Control : uint8_t { kA, kB, kC, kZ, kOne, kTwo, kPlus, kMinus, kHome, kUp, kDown, kLeft, kRight, kShake, kCount };

struct Bindings {
    Source control[kCount];
    Source stick;   // the Nunchuk's stick: one keycap ("WASD", or arrows) or a gamepad stick
};

// One texture to redraw.
struct Texture {
    const char* name;
    uint64_t hash;      // XXH64 of the texels as the disc has them
    uint16_t width, height;
    uint8_t format;     // GX_TF_*
};

// The textures, and the one whose hash, size and format these are (nullptr: none of them).
const std::vector<Texture>& Textures();
const Texture* Find(uint64_t hash, uint32_t width, uint32_t height, uint32_t format);

// The texels (GX tiles, big-endian) as RGBA rows, for the formats of Textures().
std::vector<uint8_t> Decode(const Texture& texture, const uint8_t* texels);

// Redraws rgba (texture's size, the decoded original) with the icons of style for bindings; false when nothing in it
// changes (Style::Wii, or no cell of the texture has a binding).
bool Redraw(const Texture& texture, std::vector<uint8_t>& rgba, Style style, const Bindings& bindings);

// The label font (Roboto Medium); before the first Redraw.
void SetFont(const unsigned char* ttf);

}   // namespace GlyphIcons
