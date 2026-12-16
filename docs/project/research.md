# Initial research (15/12/2026)

Game copy: Super Mario Galaxy 2, USA, `SB4E01` revision 0 (disc title "SUPER MARIO GALAXY MORE"), extracted with
`dtk disc extract` (decomp-toolkit 1.9.1). `sys/main.dol` SHA-1 `7d79810889824edd01c4ff02624713060a69818c`, the same
DOL that the Garigari decompilation matches (`config/SB4E01/config.yml`).

## The executable

- `sys/main.dol`: the whole game. Garigari's `config/SB4E01/symbols.txt` names 50 345 functions and its `splits.txt`
  maps them to 2 354 source files.
- `files/ModuleData/HomeButtonMenuWrapperRSO.rso`: the Home Menu, a relocatable module (RSO) linked into the heap at
  boot; its imports resolve by name through `files/ModuleData/product.sel`, the export table of `main.dol`.
- At boot the game copies its exception handlers to low memory (0x80000500, 0x80000800, 0x80000900, 0x80000C00):
  code that runs but is not at its address in the DOL.
- Idle loop of the OS thread at 0x805BCCB0 (the same in the three regions, per smg2-recomp).

## Wii hardware

- CPU: Broadway, PowerPC 750CL at 729 MHz, with paired singles (2 × float32 SIMD) and quantized loads and stores.
- GPU: Hollywood, fixed-function GX pipeline (TEV), 3 MB embedded memory (EFB for the frame, texture cache).
- Memory: 24 MB MEM1 at 0x80000000 and 64 MB MEM2 at 0x90000000.
- Sources: [WiiBrew Broadway](https://wiibrew.org/wiki/Broadway), [WiiBrew PowerPC](https://www.wiibrew.org/wiki/PowerPC).

## Sources

Every source used, with its license and what is taken from it. From MIT, Apache, CC0 and GPL-3.0-compatible sources
code may be taken, citing it; from GPL-2.0-only ones and from those without a license, only ideas.

| Source | License | What is used |
|---|---|---|
| [patchzyy/Wiicompiled](https://github.com/patchzyy/Wiicompiled) | GPL-3.0 | The base of this repo, with its history: the translator (`recomp/translator`, C#, PowerPC to C++), the runtime (`runtime/`, OS/GX/DVD/NAND/VI/AX/WPAD host code) and its build. Mario Kart Wii specifics are removed or adapted |
| [patchzyy/aurora-wiicompiled](https://github.com/patchzyy/aurora-wiicompiled), fork of [encounter/aurora](https://github.com/encounter/aurora) | MIT | `third_party/aurora`: GX on WebGPU (Dawn: Vulkan, D3D12, Metal), SDL3 window and input. Through [adriadam10/aurora-wiicompiled](https://github.com/adriadam10/aurora-wiicompiled), branch `twoxy`: patchzyy's plus this project's changes (frame shots), merged from it as it moves |
| [adriadam10/mkw-recomp](https://github.com/adriadam10/mkw-recomp) | MIT | Same author. Its boot-run tools: `tools/runner` (launch, control FIFO, outcome and summary) and `tools/imagen` (contact sheet, shot against reference, folder comparison), and the control channel of `runtime/core/base/ctl.c` (`runtime/src/ctl.cpp`), and the turbo's seqlock clock of `runtime/core/hacks/turbo.c` (`runtime/include/game_clock.h`), and its start screen `runtime/ui/launcher/` (`launcher/src/`: game files, mods from GameBanana, self-update), and its `tools/mod/gamebanana.py` and `happy_eyeballs.py` (`tools/mod/`, with GameBanana's SMG2 id) and the unpacking of its `import.py`, and its languages: `tools/i18n/`, the catalog `ui_text.c`/`ui_text_cat.h` (`launcher/src/ui_text.*`), `ui/menu/ui_bidi.cpp` and its Dear ImGui change (`launcher/patches/imgui-bidi.patch`), `menu_look.cpp`'s fonts and `plat_font_path`, and the translations of its `i18n/ui/*.po` whose English is ours (`catalog.py seed`), and its button icons (`runtime/ui/glyphs/glyph_draw.c` as `runtime/src/glyphs/glyph_draw.cpp`, and the way of redrawing a font's button cells of `glyphs.c`), and its log's frame-time summary, head and size cap (`runtime/src/perf_stats.cpp`, `main.cpp`) and `tools/github/logrow.py` (`tools/runner/logrow.py`), and its launcher's GPU check, last-run note, `plat_desktop_shortcut` (`launcher/src/launcher_gpu.cpp`, `launcher_lastrun.cpp`, `launcher_shortcut.cpp`) and Add to Steam (`tools/prepare/steam.py` and its tests as `tools/steam/`) |
| [Revivedx/SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) (branch `exp/recorder`) | MIT | Through mkw-recomp: the signed-distance shapes, the label placement and the Xbox, PlayStation, keycap and mouse icons of `runtime/nvn/glyphs.c` (`runtime/src/glyphs/glyph_draw.cpp`) |
| [ocornut/imgui](https://github.com/ocornut/imgui) `misc/fonts/Roboto-Medium.ttf` | Apache-2.0 (the font) | The button icons' labels, `#embed`ed from the copy Aurora fetches (`runtime/cmake/RuntimeLibrary.cmake`) |
| [ThatNintendoNerd/galaxy_save_data](https://github.com/ThatNintendoNerd/galaxy_save_data) | MIT | Its `galaxy2_save_data_json` release (v0.2.0), run by `tools/save/save.py` to turn a `GameData.bin` into JSON and back; its docs of the save format (`docs/galaxy2/`) |
| [dolphin-emu/dolphin](https://github.com/dolphin-emu/dolphin) | GPL-2.0-or-later | The emulated Wii Remote and its mapping, to port with credit: per-slot source (none, emulated, real), `WiimoteEmu` (EEPROM, IR camera, Nunchuk, shake and tilt dynamics, the extension encryption already in `runtime/src/wiimote/wiimote_ext_crypto.cpp`) and `InputCommon` (expressions, profiles, IMU pointer, DSU). Also, as a separate tool and never in the runtime, the reference captures of `tools/imagen/dolphin_ref.sh` (its binary at 1x, lossless frame dump, Pipes input) |
| [SMGCommunity/Garigari](https://github.com/SMGCommunity/Garigari) | CC0-1.0 | `config/SB4E01/symbols.txt` and `splits.txt`: function names and boundaries for the function map. The project rejects AI-made contributions: nothing is sent upstream |
| [SMGCommunity/Petari](https://github.com/SMGCommunity/Petari) | CC0-1.0 | Super Mario Galaxy 1 decompilation: knowledge of the engine shared with SMG2 |
| [SMGCommunity/Syati](https://github.com/SMGCommunity/Syati) | none | Only knowledge: SMG2 headers and symbols |
| [encounter/decomp-toolkit](https://github.com/encounter/decomp-toolkit) | Apache-2.0 | `dtk disc extract` for the disc image; DOL/REL/RSO analysis |
| [WitherBlitz/NSMB-Wii-Recompilation](https://github.com/WitherBlitz/NSMB-Wii-Recompilation) | GPL-3.0 | How a second game was ported onto Wiicompiled: runtime address map (`RuntimeAddressMap`), boot REL pre-linking, function map from a decomp |
| [Vyzroh/smg2-recomp](https://github.com/Vyzroh/smg2-recomp) | GPL-3.0 | Only knowledge (it runs inside Dolphin through ModernGekko: the SDK runs translated on emulated hardware, with Dolphin's JIT as fallback): the exception vectors and the Home Menu RSO built from the disc, RSO placement per region, the idle loop at 0x805BCCB0, the EFB uses of SMG2 (Star Bit pointer depth peeks, bloom, water) |
| [mpolizel/SMG2WiiRecomp](https://github.com/mpolizel/SMG2WiiRecomp) | MIT | SMG2 USA on wiikit, reaching the first galaxy. Its runtime decodes the GX FIFO, which this project does not do, so it is not a base. To take, with credit: JAudio's DSP micro-code for SMG2 (`jaudio.cpp` in `patches/wiikit-smg2.patch`), depth textures (the game clears depth with a textured quad), the Remote sampled at 200 Hz for the spin, and the test tools (`tools/pilot.py`, `run.sh`, `smg2.cpp`; taken: `tools/wavinfo.py`, as `tools/runner/wavinfo.py`; `runtime/jaudio.cpp`, as `runtime/src/hle/audio/jaudio_dsp.cpp`) |
| [vs-sr-dev/wiikit](https://github.com/vs-sr-dev/wiikit) | MIT | The kit under SMG2WiiRecomp and ten other Wii ports: recompiler and a runtime that stands in for the hardware (GX FIFO, DSP, IOS). Knowledge of IOS, NAND, KPAD/WPAD across SDK versions. Taken, with credit: the RSO and `.sel` formats and relocation rules of `rso.py` (ported to `Translator.Core/Parsing/Rso/` and `tools/symbols/census.py`), and the idea of hooking `RSOLinkListFixed` to learn where the game linked a module (`runtime/rso.cpp`) |
| [Producdevity/starlet](https://github.com/Producdevity/starlet) | GPL-3.0 | Only knowledge so far: SMG1's JASystem DSP micro-code modelled and checked against Dolphin's LLE (`docs/DSP-microcode.md`), TEV and EFB copies |
| [Zontex/wii-recomp](https://github.com/Zontex/wii-recomp) | GPL-3.0 | Only knowledge so far (it keeps a PowerPC interpreter as fallback): IOS, Bluetooth and Wii Remote, SDK functions matched by instruction hash |
| [HopeAero/MLBPowerPros2008Recomp](https://github.com/HopeAero/MLBPowerPros2008Recomp) | GPL-3.0 | Only knowledge so far: another game on Wiicompiled, with a REL translated beside the DOL |
| [riidefi/mkw](https://github.com/riidefi/mkw) | CC0-1.0 | `config/RMCP01/symbols.txt`: names of the Mario Kart Wii PAL addresses the runtime inherited, matched to SMG2 by `tools/symbols/runtime_addresses.py` |
| [SirWinstonChurchillTheFirst/super-mario-galaxy-native](https://github.com/SirWinstonChurchillTheFirst/super-mario-galaxy-native) | GPL-3.0 | Only knowledge so far: static recomp of SMG1 (Vulkan GX, AX mixer, IOS) |
| [keepvaibin/nebula](https://github.com/keepvaibin/nebula) | GPL-3.0 | Only knowledge so far: SMG1 port (Nebula 1 a static recomp, Nebula 2 built on Petari) |
| [arelkair/wiiparty-recomp](https://github.com/arelkair/wiiparty-recomp) | GPL-3.0 | Only knowledge so far: AX microcode recompiled, REL support |
| [ExpansionPak/DolRecomp](https://github.com/ExpansionPak/DolRecomp) | GPL-3.0 | Only knowledge so far: GameCube/Wii recompiler (C and LLVM backends) |
| [TwilitRealm/dusklight](https://github.com/TwilitRealm/dusklight) | CC0-1.0 | Only knowledge so far: a decomp-based PC port on Aurora |

## Other Wii and GameCube projects

Seen on 15/12/2026 and not used yet: `Zontex/wii-recomp` (GPL-3.0), `yunophilia/CastawayRecomp` (GPL-2.0, Dolphin
code), `ant0-blase/GekkoAOT` (GPL-3.0+), `ExpansionPak/ModernGekko` (GPL-3.0, Dolphin-derived runtime),
`sp00nznet/gcrecomp`, `mpolizel/SMG2WiiRecomp` (MIT, on wiikit), `Dxrmy/Supernova` (GPL-3.0, SMG2 on Garigari),
`classicrob/MacioGalaxy` (CC0, SMG1 on Petari and Aurora), `chrissotraidis/galaxypad` (GPL-3.0). Decompilations
with progress on [decomp.dev](https://decomp.dev): Pikmin 2, Twilight Princess, The Wind Waker, Super Mario Sunshine,
Skyward Sword.
