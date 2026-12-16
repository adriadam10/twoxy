# Guide for coding agents

Read this before changing twoxy with an AI agent. The rules are those of [CONTRIBUTING.md](CONTRIBUTING.md); this
file says how to work by them.

## What this is

A static recompilation of Super Mario Galaxy 2 (Wii, USA `SB4E01`) to native code: the game's PowerPC code becomes
C++ ([recomp/translator](recomp/translator/README.md)), and the runtime ([runtime/](runtime/)) replaces the console
(OS, GX through Aurora, DVD, NAND, VI, AX audio, Wii Remote). Every folder has a README: read it before opening the
code. Sources and their licenses: [docs/project/research.md](docs/project/research.md#sources).

## Hard rules

- **No emulation.** No PowerPC interpreter or JIT at runtime, not even as a fallback, and no emulation of the GX FIFO
  below the GX API. If a fix seems to need one, it is the wrong fix.
- **Nothing of the game in git.** No game code, assets or anything generated from them (C++, dumps, screenshots).
  Generated output lives in `build/`.
- **No online services.** Nothing that talks to or stands in for Nintendo's online services (WiiConnect24, Nintendo
  Wi-Fi Connection) or redirects their hostnames.
- **Licenses.** This repo is GPL-3.0. Copy code only from GPL-3.0-compatible projects (MIT, Apache-2.0, CC0,
  GPL-2.0-or-later such as Dolphin, GPL-3.0), citing source and commit in the code and in
  [docs/project/research.md](docs/project/research.md#sources). From GPL-2.0-only projects and unlicensed ones
  (Syati), ideas only.
- **Upstream stays mergeable.** The repo keeps Wiicompiled's history and merges its fixes: move or rewrite its files
  only when SMG2 needs it, and keep its structure inside `recomp/translator` and `runtime/`.
- **Console defaults.** Settings for weaker hardware are options; the default is what the console does.
- **Fix, don't disable.** A feature that causes a bug is fixed where it breaks, not switched off.

## Before you guess, look

- Function names and boundaries: the SMG2 decompilation's symbol map (Garigari, `config/SB4E01/symbols.txt`), the
  same DOL as ours.
- How Wiicompiled solved it for Mario Kart Wii, and how NSMB-Wii-Recompilation ported it to a second game.

## Testing

- Translator: `dotnet test recomp/translator/Translator.sln -c Release` (no game files needed).
- Runtime: `cmake -S runtime -B build/platform -G Ninja -DMKW_BUILD_PRODUCTS=OFF -DMKW_PLATFORM_TESTS_ONLY=ON`, then
  `cmake --build build/platform` and `ctest --test-dir build/platform`.
