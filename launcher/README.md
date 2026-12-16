# launcher

`twoxy-launcher`, the start screen before the game: the game files (the player's own disc), mods from GameBanana,
settings and updates; it starts `WiiCompiled`. A separate program, so the game binary stays as it is.

Copied from [mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `runtime/ui/launcher/` (MIT, same author;
`THIRD-PARTY-NOTICES.md`), a Nintendo Switch recompilation: what is Switch-only (dumps, `exefs` patches, its shader
and upscaler libraries) goes, and Wii's comes in (a disc checked by its `main.dol`, Riivolution mods for
`runtime/src/hle/storage/riivolution.cpp`).

Status: builds (`tools/build/launcher.sh`) with its window and a main page whose Play starts `WiiCompiled` (next to
the launcher, or the build tree's `build/smg2/native/`, or `TWOXY_GAME_EXE`) and comes back when it ends; the rest
of `src/` is the copy as it was, added to `CMakeLists.txt` file by file as it is adapted. Test hooks:
`TWOXY_LAUNCHER_SHOT=<frame>` saves that frame to `TWOXY_LAUNCHER_SHOT_OUT` and quits; `TWOXY_LAUNCHER_PLAY=1`
presses Play once; `TWOXY_LAUNCHER_PAGE=settings` and `TWOXY_LAUNCHER_TAB=<n>` open the Settings page and a tab
(`TWOXY_LAUNCHER_SCROLL=<0..1>` scrolls it that far down); `TWOXY_LAUNCHER_GAME_ERROR=<code>` shows the home page
as after a game that stopped with that code (the note and its log button);
`TWOXY_LAUNCHER_SHORTCUT=1` and `TWOXY_LAUNCHER_STEAM=1` press the Advanced tab's Create shortcut and Add to Steam once (with `HOME` set to a scratch folder, it
leaves the desktop alone); `TWOXY_LAUNCHER_GPU_REPORT=<file>` takes the game's GPU answer from that file instead of `WiiCompiled --gpu-report`
(lines `gpu<TAB>vulkan<TAB>none<TAB><TAB>reason`, or `CPU` and a name: the main page's warning without breaking the GPU);
`TWOXY_LAUNCHER_LANG=<lang>` shows it in that language without touching `Config.toml`; `TWOXY_LAUNCHER_SHOT_INTRO=1` lets the main page's intro play during a shot (a frame mid-intro).
Languages: mkw-recomp's 25, chosen on the Settings page's Language tab (`[launcher] language`, and the game's own
`[game] language` among the disc's English, French and Spanish). The texts are `i18n/ui/` (gettext), turned into C
by `tools/i18n/catalog.py` at build time; the fonts behind Bubblegum Sans (Roboto, Arabic, Hindi's syllables) are
made by `tools/i18n/fonts.py`, and Chinese, Japanese, Korean and Thai come from the system's fonts.
Settings (screen and graphics, sound, controls) are the game's own `Config.toml`, in the `UserData` the game uses,
read and written with `runtime/include/runtime_config.h`.

| Path | What it is |
|---|---|
| `CMakeLists.txt` | The program: SDL3 from the system, Dear ImGui fetched (Aurora's tag), the sources built so far |
| `src/` | The launcher's sources: entry point and main page (`main.cpp`), window and look (`launcher_renderer`, `launcher_look`, `launcher_backdrop`, `launcher_logo`, `launcher_brand`, `menu_look`), and, not built yet, the pages (`launcher.cpp`), game files (`launcher_setup`, `launcher_finddumps`), mods (`mods*`, `mod_page`) and updates (`launcher_update`) |
| `src/shim/` | What the copied sources asked of mkw-recomp's runtime, written small for this program: `rt_log`, `launcher_plat` (files, the program's folder, the system's CJK and Thai fonts) |
| `patches/` | `imgui-bidi.patch`, applied to the fetched Dear ImGui: Arabic lines drawn right to left |
| `third_party/` | stb_image and the Roboto font (`third_party/README.md`); nanosvg is the runtime's (`runtime/third_party/nanosvg`) |
