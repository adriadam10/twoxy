# launcher

`twoxy-launcher`, the start screen before the game: the game files (the player's own disc), mods from GameBanana,
settings and updates; it starts `WiiCompiled`. A separate program, so the game binary stays as it is.

Copied from [mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `runtime/ui/launcher/` (MIT, same author;
`THIRD-PARTY-NOTICES.md`), a Nintendo Switch recompilation: what is Switch-only (dumps, `exefs` patches, its shader
and upscaler libraries) goes, and Wii's comes in (a disc checked by its `main.dol`, Riivolution mods for
`runtime/src/hle/storage/riivolution.cpp`).

Status: copied as it was, not built yet; it is adapted file by file.

| Folder | What it is |
|---|---|
| `src/` | The launcher's sources: window and pages (`launcher*.cpp`), game files (`launcher_setup`, `launcher_finddumps`), mods (`mods*`, `mod_page`), updates (`launcher_update`) |
