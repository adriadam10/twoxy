# runtime/third_party

Libraries vendored into the runtime, each with its license inside its folder; the notices are in the repository's
`THIRD-PARTY-NOTICES.md`.

| Folder | What it is | License |
|---|---|---|
| `cryptopp/` | Crypto++ 8.9.0: SHA-1 and the sect233r1 ECDSA keys and signatures of saves (portable sources only) | Boost 1.0 / public domain |
| `libco/` | libco v20, cooperative threads for the guest's threads (Linux, Intel macOS) | ISC (`valgrind.h`: BSD-style) |
| `nanosvg/` | `nanosvg.h` and `nanosvgrast.h` from [memononen/nanosvg](https://github.com/memononen/nanosvg) @ 239e102e, unchanged (mkw-recomp's copy): `src/app_icon.cpp` draws the logo with them, for the window icons and the launcher's marks | zlib (top of each file) |
| `pugixml/` | pugixml 1.15, the Riivolution XML reader (also the launcher's) | MIT |
| `toml11/` | toml11 4.4.0, `Config.toml` (also the launcher's, through `runtime_config.h`) | MIT |
