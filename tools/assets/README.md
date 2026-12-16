# tools/assets

Readers of the game's own files, to check what the renderer receives against what the disc holds. They read from
`game/` and write nothing to the repo.

| File | What it does | Usage |
|---|---|---|
| `tex1.py` | The TEX1 textures of the J3D models in a RARC archive (format, size, mips, first bytes; `--out` writes each base level raw), or `--census` the format counts of every archive | `python3 tools/assets/tex1.py game/files/ObjectData/BeyondTitleSky.arc`, `python3 tools/assets/tex1.py --census game/files` |
| `bcsv.py` | The BCSV tables (JMap) of a RARC archive, with field names resolved by hash against the DOL's strings (`#hash` when none matches): which music a stage plays, each object's sounds | `python3 tools/assets/bcsv.py game/files/AudioRes/Info/StageBgmInfo.arc [--table StageBgmInfo.bcsv] [--grep FileSelect]` |
| `brfnt.py` | A BRFNT font of a RARC archive: grid, character map, and `--out` each sheet and a contact sheet with every character over its cell (which cell is which icon) | `python3 tools/assets/brfnt.py game/files/LocalizeData/UsEnglish/LayoutData/Font.arc PictureFont.brfnt --out scratchpad/tmp/picfont` |
| `tpl.py` | The TPL textures of layout archives (size, GX format), and `--out` each as PNG | `python3 tools/assets/tpl.py game/files/LayoutData/IconAButton.arc --out scratchpad/tmp/tpl` |
| `gx.py` | GX texture formats (I4, I8, IA4, IA8, RGB565, RGB5A3) to RGBA, and TPL files, shared by the readers above | imported |
| `rarc.py` | Yaz0 and RARC, shared by the readers above | imported |
