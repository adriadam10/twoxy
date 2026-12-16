# launcher/third_party

Libraries the launcher (`twoxy-launcher`) compiles in, copied from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `runtime/third_party/`, unchanged. nanosvg moved to `runtime/third_party/nanosvg` (the game draws the logo for its window icon too). SDL3, Dear ImGui and the
font are not here: `launcher/CMakeLists.txt` finds SDL3 and fetches ImGui (the tag Aurora pins) and Bubblegum Sans.

| Folder | What it is | License |
|---|---|---|
| `stb/` | `stb_image.h` v2.30 from [nothings/stb](https://github.com/nothings/stb) @ 048d2aa5: `mods_browse.cpp` decodes GameBanana's preview pictures (JPEG, PNG) | MIT or public domain (end of the file) |
| `fonts/` | The license of Bubblegum Sans, the launcher's letters (the free font closest to the game's menu font). The font itself is not in the repository: `CMakeLists.txt` fetches it from [google/fonts](https://github.com/google/fonts/tree/main/ofl/bubblegumsans) at a pinned commit, checks its SHA-256, and `src/menu_look.cpp` embeds it | SIL OFL 1.1 (`LICENSE-BubblegumSans.txt`) |
