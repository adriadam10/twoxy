# runtime/src/glyphs

The button icons of the game's texts and menus for the device in use: the key or mouse button bound to each Wii
control, or the gamepad button with its family's look (Xbox, PlayStation, Nintendo), switching by itself to the
device used last. `[controller] button_icons` in `Config.toml` (`auto`, `wii`, `xbox`, `playstation`, `nintendo`,
`keyboard`) forces one; the launcher's Controls tab sets it.

| File | What it does |
|---|---|
| `glyph_icons.h`, `glyph_icons.cpp` | The game's icon textures (PictureFont's sheets, the layouts' A buttons, the spin's guidance photos) by XXH64, which cell is which Wii control, decoding them and redrawing them for a style and its bindings. No runtime dependency: it can run on the disc's files alone |
| `glyph_draw.h`, `glyph_draw.cpp` | The drawing: Xbox and PlayStation buttons, keycaps, mice and D-pads as signed-distance shapes, labels in Roboto Medium (Dear ImGui's copy, `#embed`ed). From mkw-recomp (MIT) and SavageWindRecomp (MIT) |
| `glyphs.cpp` | The runtime side (`include/glyphs.h`): catches the textures at `GXInitTexObj`, reads the keyboard's and the gamepad's bindings and the device used last, and swaps Aurora's replacements when they change |

Which cell is which button: `python3 tools/assets/brfnt.py game/files/LocalizeData/UsEnglish/LayoutData/Font.arc
PictureFont.brfnt --out DIR` draws the font's characters over their cells.
