# launcher/third_party

Libraries the launcher (`twoxy-launcher`) compiles in, copied from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `runtime/third_party/`, unchanged. SDL3, Dear ImGui and the
font are not here: `launcher/CMakeLists.txt` finds SDL3 and fetches ImGui (the tag Aurora pins) and Bubblegum Sans.

| Folder | What it is | License |
|---|---|---|
| `nanosvg/` | `nanosvg.h` and `nanosvgrast.h` from [memononen/nanosvg](https://github.com/memononen/nanosvg) @ 239e102e: `launcher_brand.cpp` rasterises the GitHub and Discord marks with them | zlib (top of each file) |
| `stb/` | `stb_image.h` v2.30 from [nothings/stb](https://github.com/nothings/stb) @ 048d2aa5: `mods_browse.cpp` decodes GameBanana's preview pictures (JPEG, PNG) | MIT or public domain (end of the file) |
| `fonts/` | The license of Bubblegum Sans, the launcher's letters (the free font closest to the game's menu font). The font itself is not in the repository: `CMakeLists.txt` fetches it from [google/fonts](https://github.com/google/fonts/tree/main/ofl/bubblegumsans) at a pinned commit, checks its SHA-256, and `src/menu_look.cpp` embeds it | SIL OFL 1.1 (`LICENSE-BubblegumSans.txt`) |
