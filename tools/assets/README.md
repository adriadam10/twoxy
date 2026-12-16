# tools/assets

Readers of the game's own files, to check what the renderer receives against what the disc holds. They read from
`game/` and write nothing to the repo.

| File | What it does | Usage |
|---|---|---|
| `tex1.py` | The TEX1 textures of the J3D models in a RARC archive (format, size, mips, first bytes; `--out` writes each base level raw), or `--census` the format counts of every archive | `python3 tools/assets/tex1.py game/files/ObjectData/BeyondTitleSky.arc`, `python3 tools/assets/tex1.py --census game/files` |
