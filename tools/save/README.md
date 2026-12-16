# save

Super Mario Galaxy 2 saves at a chosen point of the game, for tests of later parts without replaying the start.

| File | What it is |
|---|---|
| `save.py` | Applies a preset to the `GameData.bin` the game wrote in the run NAND (`build/smg2/native/UserData/NAND/title/00010000/53423445/data/`), through [galaxy2_save_data_json](https://github.com/ThatNintendoNerd/galaxy_save_data) (MIT, v0.2.0, fetched to `build/tools/` and checked by SHA-256); without `--apply`, prints the edits | `tools/save/save.py mundo1 [--apply]` |
| `presets/` | Presets as a few edits in text: event flags, galaxy states (`Closed`, `New`, `Opened`) and stars, the world. `mundo1`: after the prologue, World 1 entered and Sky Station's first star; file 1 starts on Starship Mario |

The save itself is never in the repo: a boot that picks file 1, takes OK and an icon makes the game write one
(`tools/runner/README.md`), and presets edit that one.
