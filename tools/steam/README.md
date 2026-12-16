# tools/steam

The launcher's Add to Steam (Settings, Advanced, Shortcuts): twoxy as a non-Steam game of every Steam user on the PC,
for Big Picture and the Steam Deck's Gaming Mode. Ported from [mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s
`tools/prepare/steam.py` and its tests (MIT, same author). The launcher draws the library images from the logo
(`launcher/src/launcher_steam.cpp`) and runs the script with the Python it finds (`launcher_tool.h`), so a package
must carry this folder.

| File | What it does | Usage |
|---|---|---|
| `steam.py` | An entry in each user's binary `config/shortcuts.vdf` (the same executable is replaced, not doubled) and the images in `config/grid/` under the appid Steam derives, the player's own images kept; prints `done <updated> <running> [<skipped>]` or `error <code> <detail>` | `python3 tools/steam/steam.py add --name NAME --exe PROGRAM --dir FOLDER --art DIR` |
| `test_steam.py`, `test_steam_utf8.py` | The file read back as written, entries kept and replaced, the images, the result line in UTF-8 on any code page | `uv run --with pytest pytest tools/steam` |
