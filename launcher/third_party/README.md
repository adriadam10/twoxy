# launcher/third_party

Libraries the launcher (`twoxy-launcher`) compiles in, copied from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `runtime/third_party/` and `runtime/ui/fonts/`, unchanged.
SDL3 and Dear ImGui are not here: `launcher/CMakeLists.txt` finds SDL3 and fetches ImGui (the tag Aurora pins).

| Folder | What it is | License |
|---|---|---|
| `nanosvg/` | `nanosvg.h` and `nanosvgrast.h` from [memononen/nanosvg](https://github.com/memononen/nanosvg) @ 239e102e: `launcher_brand.cpp` rasterises the GitHub and Discord marks with them | zlib (top of each file) |
| `stb/` | `stb_image.h` v2.30 from [nothings/stb](https://github.com/nothings/stb) @ 048d2aa5: `mods_browse.cpp` decodes GameBanana's preview pictures (JPEG, PNG) | MIT or public domain (end of the file) |
| `fonts/` | `Roboto-Medium.ttf`, embedded by `src/menu_look.cpp` (`#embed`) | Apache-2.0 (`LICENSE-Roboto.txt`) |
