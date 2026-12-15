# games

One folder per translated program: its `recomp.yml` (game id, hashes, memory, SDA bases, entry points, function
map, runtime paths) and the data it names. Paths inside a manifest are relative to `workspace_root`, the repo root.

| Folder | What it is |
|---|---|
| `smg2/` | Super Mario Galaxy 2, USA rev 0 (`SB4E01`): `recomp.yml` and `MAP.txt` (from `tools/symbols/garigari_map.py`) |
| `examples/` | `generic-dol.yml`, the template for a new DOL |
| `mkwii/`, `mkwii-ntsc-u/`, `mkwii-ntsc-j/` | Mario Kart Wii manifests inherited from Wiicompiled; the translator tests still read them |
