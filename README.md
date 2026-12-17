<p align="center"><img src="docs/images/logo.svg" width="128" alt="twoxy logo"></p>

<h1 align="center">twoxy</h1>

<p align="center">
  <b>Super Mario Galaxy 2 (Wii) statically recompiled to run natively on PC.</b>
</p>

> [!NOTE]
> **twoxy is no longer developed (December 2026).** [FaceShip](https://github.com/tangerineturtle1/Faceship), a static
> recompilation of the same game in Rust, already plays the whole game. Use it instead; our help goes there now.
> Congratulations to its authors. This repository stays archived as it was.

twoxy translates the game's PowerPC code into C++ ahead of time and runs it with a native runtime: no emulator, no
interpreter and no JIT at runtime. Graphics go through [Aurora](https://github.com/encounter/aurora) (GX on WebGPU:
Vulkan, D3D12, Metal).

> [!IMPORTANT]
> There is no Nintendo code, no assets and no game data in this project. You need your own dump of the USA disc
> (`SB4E01`, revision 0). The translation runs on your machine against your copy.

## Status

Early: the base is in place and the game does not boot yet. The supported version is the USA disc, `SB4E01` rev 0
(`main.dol` SHA-1 `7d79810889824edd01c4ff02624713060a69818c`).

## Building

Requirements on Linux: .NET 8 SDK 8.0.4xx or newer (the 8.0.1xx band's compiler is too old for the translator's
analyzers), CMake ≥ 3.25, Ninja, Clang, and the Vulkan, SDL and Wayland/X11 development packages Aurora needs.

```sh
git clone --recursive https://github.com/adriadam10/twoxy && cd twoxy
dotnet build recomp/translator/Translator.sln -c Release
dotnet test recomp/translator/Translator.sln -c Release
```

The steps from a disc image to an executable are being ported to SMG2; `recomp/translator/README.md` documents the
translator commands.

## Layout

| Folder | What it is |
|---|---|
| `recomp/translator` | The translator: PowerPC (Broadway) to C++, in C# |
| `recomp/games` | Per-game manifests (`recomp.yml`) and function maps |
| `runtime` | The native runtime (C++): memory, OS, GX through Aurora, DVD, NAND, VI, AX audio, Wii Remote |
| `third_party/aurora` | Aurora (submodule: [our fork](https://github.com/adriadam10/aurora-wiicompiled), branch `twoxy`, over patchzyy's) |
| `launcher` | The start screen before the game: game files, mods from GameBanana, updates (copied from mkw-recomp, being adapted) |
| `tools` | Build and analysis scripts |
| `i18n` | The launcher's translations (gettext files) |
| `docs` | Project docs: [research and sources](docs/project/research.md) |
| `.github` | CI (`workflows/ci.yml`), Dependabot, the pull request template, issue and discussion forms, and the labels issues get from their forms (`labeler.yml`). No README of its own there: GitHub would show it as the repository's |

## Credits

twoxy is built on [Wiicompiled](https://github.com/patchzyy/Wiicompiled), the Mario Kart Wii static recompilation
by patchzyy and contributors, whose history this repository keeps. Every other source, with its license and what is
taken from it, is listed in [docs/project/research.md](docs/project/research.md#sources). Third-party licenses:
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## License

[GPL-3.0](LICENSE), as Wiicompiled.
