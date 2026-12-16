// The game's button icon textures redrawn for the player's device (glyph_icons.h). The cell meanings come from
// dumping PictureFont.brfnt with tools/assets/brfnt.py; the way of redrawing (find the game's glyph box, draw the
// device's button in it with glyph_draw.cpp) is mkw-recomp's runtime/ui/glyphs/glyphs.c (MIT, see glyph_draw.cpp).
#include "glyph_icons.h"

#include "glyph_draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace GlyphIcons {
namespace {

constexpr uint8_t kIA4 = 2, kRGB565 = 4, kRGB5A3 = 5;   // GX_TF_*

// PictureFont's sheets: 3x7 cells of 36x35, 37 apart across and 36 down (a pixel between them); glyph g is cell
// g % 21 of sheet g / 21.
constexpr int kCellW = 36, kCellH = 35, kPitchX = 37, kPitchY = 36, kCols = 3, kPerSheet = 21;

enum class Meaning : uint8_t { Control, Stick, Dpad };
struct Cell {
    uint8_t glyph;
    Meaning meaning;
    Control control;
};

// The cells that are a Remote or Nunchuk button (casillas.md); the Remote and the Nunchuk themselves, the pointer and
// everything else keep the game's drawing.
constexpr Cell kCells[] = {
    {1, Meaning::Control, kA},       {2, Meaning::Control, kB},     {3, Meaning::Control, kC},
    {6, Meaning::Control, kOne},     {7, Meaning::Control, kTwo},   {16, Meaning::Stick, kCount},
    {20, Meaning::Dpad, kCount},     {23, Meaning::Control, kHome}, {24, Meaning::Control, kMinus},
    {25, Meaning::Control, kPlus},   {26, Meaning::Control, kZ},    {68, Meaning::Control, kUp},
    {69, Meaning::Control, kDown},
};

enum class Use : uint8_t { FontSheet, Button, ShakeBadge };
struct Entry {
    Texture texture;
    Use use;
    int sheet;   // FontSheet: which one
};

const std::vector<Entry>& Entries() {
    static const std::vector<Entry> entries = {
        {{"PictureFont sheet 0", 0x69579a757fba6b12ull, 128, 256, kRGB5A3}, Use::FontSheet, 0},
        {{"PictureFont sheet 1", 0x7780f7f6ea3b7e70ull, 128, 256, kRGB5A3}, Use::FontSheet, 1},
        {{"PictureFont sheet 3", 0x5bad2ba8ea7dfbd5ull, 128, 256, kRGB5A3}, Use::FontSheet, 3},
        {{"IconAButton MyIconAButton00", 0x13bce5749bdf8d96ull, 48, 48, kIA4}, Use::Button, 0},
        {{"IconAButton MyIconAButton01", 0x9a47da88341f0c3eull, 40, 40, kIA4}, Use::Button, 0},
        {{"DPDPointer MyPointerAButton", 0xde7c72fc07bc15b1ull, 24, 24, kRGB5A3}, Use::Button, 0},
        {{"SpinGuidance ImSpinGuidance7New", 0x4c36e2a4103a6dc9ull, 128, 128, kRGB565}, Use::ShakeBadge, 0},
        {{"SpinGuidance ImSpinGuidance8New", 0x4c32b75c31135a16ull, 128, 128, kRGB565}, Use::ShakeBadge, 0},
        {{"SpinGuidance ImSpinGuidance9New", 0x850960dc04d21766ull, 128, 128, kRGB565}, Use::ShakeBadge, 0},
    };
    return entries;
}

const Entry& EntryOf(const Texture& texture) {
    for (const Entry& e : Entries()) {
        if (e.texture.hash == texture.hash) return e;
    }
    return Entries().front();
}

// ---- decoding
uint8_t Expand(uint32_t v, int bits) { return static_cast<uint8_t>(v * 255 / ((1u << bits) - 1)); }

void Texel(uint8_t format, uint32_t v, uint8_t* p) {
    if (format == kIA4) {
        p[0] = p[1] = p[2] = Expand(v & 15, 4);
        p[3] = Expand(v >> 4, 4);
    } else if (format == kRGB565) {
        p[0] = Expand((v >> 11) & 31, 5), p[1] = Expand((v >> 5) & 63, 6), p[2] = Expand(v & 31, 5), p[3] = 255;
    } else if (v & 0x8000) {
        p[0] = Expand((v >> 10) & 31, 5), p[1] = Expand((v >> 5) & 31, 5), p[2] = Expand(v & 31, 5), p[3] = 255;
    } else {
        p[0] = Expand((v >> 8) & 15, 4), p[1] = Expand((v >> 4) & 15, 4), p[2] = Expand(v & 15, 4);
        p[3] = Expand((v >> 12) & 7, 3);
    }
}

// ---- icons
GlyphLook Look(float size) {
    GlyphLook look{};
    const float body[3] = {242, 242, 242}, mark[3] = {85, 85, 85};
    std::copy(body, body + 3, look.body);
    std::copy(mark, mark + 3, look.mark);
    look.outline_alpha = 1.0f;   // the game's buttons have a solid black edge
    look.outline = std::max(1, static_cast<int>(std::lround(size / 18.0f)));
    return look;
}

// A gamepad input's icon, or false where the game's own fits it already: a Switch's +, - and HOME are the Remote's,
// and every gamepad's D-pad is the cross the game draws.
bool PadIcon(GlyphCanvas* c, GlyphBox b, Pad pad, Style style) {
    const bool ps = style == Style::PlayStation, nin = style == Style::Nintendo;
    // the face buttons by position: south, east, west, north
    static const char* const kXbox[] = {"A", "B", "X", "Y"};
    static const char* const kNintendo[] = {"B", "A", "Y", "X"};
    static const int kPs[] = {GLYPH_PS_CROSS, GLYPH_PS_CIRCLE, GLYPH_PS_SQUARE, GLYPH_PS_TRIANGLE};
    switch (pad) {
    case Pad::South: case Pad::East: case Pad::West: case Pad::North: {
        const int i = static_cast<int>(pad) - static_cast<int>(Pad::South);
        if (ps) glyph_ps_face(c, b, kPs[i]);
        else glyph_round(c, b, nin ? kNintendo[i] : kXbox[i]);
        return true;
    }
    case Pad::ShoulderL: glyph_tab(c, b, ps ? "L1" : nin ? "L" : "LB"); return true;
    case Pad::ShoulderR: glyph_tab(c, b, ps ? "R1" : nin ? "R" : "RB"); return true;
    case Pad::TriggerL: glyph_tab(c, b, ps ? "L2" : nin ? "ZL" : "LT"); return true;
    case Pad::TriggerR: glyph_tab(c, b, ps ? "R2" : nin ? "ZR" : "RT"); return true;
    case Pad::ThumbL: glyph_round(c, b, ps ? "L3" : "LS"); return true;
    case Pad::ThumbR: glyph_round(c, b, ps ? "R3" : "RS"); return true;
    case Pad::Start:
        if (nin) return false;
        glyph_menu_button(c, b, 1, ps);
        return true;
    case Pad::Back:
        if (nin) return false;
        glyph_menu_button(c, b, 0, ps);
        return true;
    case Pad::Guide:
        if (nin) return false;
        glyph_round(c, b, ps ? "PS" : "X");
        return true;
    case Pad::DpadUp: case Pad::DpadDown: case Pad::DpadLeft: case Pad::DpadRight: return false;
    case Pad::StickL: glyph_round(c, b, "L"); return true;
    case Pad::StickR: glyph_round(c, b, "R"); return true;
    case Pad::None: break;
    }
    glyph_tab(c, b, "-");
    return true;
}

// The icon of what presses a control, or false to keep the game's.
bool SourceIcon(GlyphCanvas* c, GlyphBox b, const Source& s, Style style) {
    switch (s.kind) {
    case Source::Kind::Key: glyph_keycap(c, b, s.label.empty() ? nullptr : s.label.c_str(), s.dirs); return true;
    case Source::Kind::Mouse: glyph_mouse(c, b, s.mouse); return true;
    case Source::Kind::Pad: return PadIcon(c, b, s.pad, style);
    case Source::Kind::None: break;
    }
    if (style == Style::Keyboard) glyph_keycap(c, b, "-", 0);
    else glyph_tab(c, b, "-");
    return true;
}

// The icon of a cell, or false to keep the game's.
bool CellIcon(GlyphCanvas* c, GlyphBox b, const Cell& cell, Style style, const Bindings& bind) {
    switch (cell.meaning) {
    case Meaning::Control: return SourceIcon(c, b, bind.control[cell.control], style);
    case Meaning::Stick:
        // a gamepad's left stick is what the game draws already (a stick seen from above)
        if (bind.stick.kind == Source::Kind::Pad && bind.stick.pad == Pad::StickL) return false;
        return SourceIcon(c, b, bind.stick, style);
    case Meaning::Dpad: {
        const Source& up = bind.control[kUp];
        if (up.kind == Source::Kind::Key && up.dirs) {
            glyph_keycap(c, b, nullptr, GLYPH_UP | GLYPH_DOWN | GLYPH_LEFT | GLYPH_RIGHT);
            return true;
        }
        return SourceIcon(c, b, up, style);   // the four elsewhere: up's, as the cell's arrow points up first
    }
    }
    return false;
}

// The box of the opaque pixels of a w x h region of rgba (row pixels wide), less the outline the icon adds around
// its body; false when the region is empty.
bool OpaqueBox(const std::vector<uint8_t>& rgba, int row, int x0, int y0, int w, int h, int outline, GlyphBox& out) {
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (rgba[(static_cast<size_t>(y0 + y) * row + x0 + x) * 4 + 3] > 200) {
                bx0 = std::min(bx0, x), bx1 = std::max(bx1, x), by0 = std::min(by0, y), by1 = std::max(by1, y);
            }
        }
    }
    if (bx1 < 0) return false;
    out = {(bx0 + bx1 + 1) / 2.0f, (by0 + by1 + 1) / 2.0f, static_cast<float>(by1 - by0 + 1 - 2 * outline),
           static_cast<float>(bx1 - bx0 + 1 - 2 * outline)};
    return true;
}

// The canvas composed and written over (replace) or onto (blend) a region of rgba.
void Put(const GlyphCanvas& cv, const GlyphLook& look, std::vector<uint8_t>& rgba, int row, int x0, int y0, int w,
         int h, bool blend) {
    static uint8_t cell[GLYPH_CELL_MAX * GLYPH_CELL_MAX * 4];
    glyph_compose(&cv, cell, static_cast<size_t>(cv.size) * 4, &look);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* s = cell + (static_cast<size_t>(y) * cv.size + x) * 4;
            uint8_t* d = &rgba[(static_cast<size_t>(y0 + y) * row + x0 + x) * 4];
            if (!blend) {
                std::memcpy(d, s, 4);
                continue;
            }
            const float a = s[3] / 255.0f;
            for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(std::lround(s[k] * a + d[k] * (1 - a)));
            d[3] = static_cast<uint8_t>(std::max<int>(d[3], s[3]));
        }
    }
}

GlyphCanvas g_canvas;   // big (two 128x128 float layers): one, reused

GlyphCanvas* Fresh(int size) {
    std::memset(&g_canvas, 0, sizeof g_canvas);
    g_canvas.size = size;
    return &g_canvas;
}

}   // namespace

const std::vector<Texture>& Textures() {
    static const std::vector<Texture> textures = [] {
        std::vector<Texture> t;
        for (const Entry& e : Entries()) t.push_back(e.texture);
        return t;
    }();
    return textures;
}

const Texture* Find(uint64_t hash, uint32_t width, uint32_t height, uint32_t format) {
    for (const Texture& t : Textures()) {
        if (t.hash == hash && t.width == width && t.height == height && t.format == format) return &t;
    }
    return nullptr;
}

std::vector<uint8_t> Decode(const Texture& texture, const uint8_t* texels) {
    const int w = texture.width, h = texture.height;
    const bool wide = texture.format != kIA4;   // IA4: 8x4 tiles of bytes; the others 4x4 tiles of u16
    const int bw = wide ? 4 : 8, bh = 4, bytes = wide ? 2 : 1;
    std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4);
    size_t i = 0;
    for (int ty = 0; ty < h; ty += bh) {
        for (int tx = 0; tx < w; tx += bw) {
            for (int y = 0; y < bh; ++y) {
                for (int x = 0; x < bw; ++x, i += bytes) {
                    const uint32_t v = bytes == 2 ? (texels[i] << 8 | texels[i + 1]) : texels[i];
                    if (tx + x < w && ty + y < h) Texel(texture.format, v, &rgba[(static_cast<size_t>(ty + y) * w + tx + x) * 4]);
                }
            }
        }
    }
    return rgba;
}

bool Redraw(const Texture& texture, std::vector<uint8_t>& rgba, Style style, const Bindings& bindings) {
    if (style == Style::Wii) return false;
    const Entry& entry = EntryOf(texture);
    const int w = texture.width;
    bool changed = false;
    if (entry.use == Use::FontSheet) {
        const GlyphLook look = Look(kCellH);
        const std::vector<uint8_t> original = rgba;
        for (const Cell& cell : kCells) {
            if (cell.glyph / kPerSheet != entry.sheet) continue;
            const int k = cell.glyph % kPerSheet, x0 = (k % kCols) * kPitchX, y0 = (k / kCols) * kPitchY;
            GlyphBox box{};
            if (!OpaqueBox(original, w, x0, y0, kCellW, kCellH, look.outline, box)) continue;
            GlyphCanvas* cv = Fresh(kCellW);
            if (!CellIcon(cv, box, cell, style, bindings)) continue;
            Put(*cv, look, rgba, w, x0, y0, kCellW, kCellH, false);
            changed = true;
        }
        return changed;
    }
    if (entry.use == Use::Button) {
        const GlyphLook look = Look(texture.height);
        GlyphBox box{};
        if (!OpaqueBox(rgba, w, 0, 0, w, texture.height, look.outline, box)) return false;
        GlyphCanvas* cv = Fresh(w);
        if (!SourceIcon(cv, box, bindings.control[kA], style)) return false;
        Put(*cv, look, rgba, w, 0, 0, w, texture.height, false);
        return true;
    }
    // the shake's photos: the shake's button in the bottom right corner
    const int size = 40;
    const GlyphLook look = Look(size);
    GlyphCanvas* cv = Fresh(w);
    const float c = w - size / 2.0f - look.outline - 8;
    if (!SourceIcon(cv, {c, c, static_cast<float>(size), size * 1.3f}, bindings.control[kShake], style)) return false;
    Put(*cv, look, rgba, w, 0, 0, w, texture.height, true);
    return true;
}

void SetFont(const unsigned char* ttf) { glyph_font_set(ttf); }

}   // namespace GlyphIcons
