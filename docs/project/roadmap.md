# Roadmap

Each stage ends in a milestone that can be checked; the next one starts when it is met.

| Stage | Work | Milestone |
|---|---|---|
| 0. Base | Game layout, repository, docs, CI, function map from Garigari, translator fixes for SMG2 | `main.dol` translates to C++ in full |
| 1. Executable | Code the game builds at boot (exception vectors, Home Menu RSO), data initializer, build shards, `tools/build/local-build.sh` for SMG2; build the ~360 MB of C++ | An SMG2 executable built from the extracted disc |
| 2. Boot | Move the runtime's ~400 SDK overrides from Mario Kart Wii addresses to SB4E01 by symbol name; Mario Kart Wii hooks out of the boot path; the OS idle loop (0x805BCCB0) | Past `OSInit`, first frame presented |
| 3. Title screen | Disc files (`.arc`, Yaz0), NAND and save data, VI pacing, GX through Aurora (EFB copies), AX/DSP audio | The title screen looks and sounds as on the console (screenshot compared) |
| 4. Playable | Wii Remote pointer, shake spin, Nunchuk; prologue, Starship Mario, the first galaxy; SMG2's EFB uses (Star Bit pointer depth peeks, bloom, water) | The first galaxy played from start to end |
| 5. Whole game | Every galaxy, save and load, Co-Star (player 2), steady 60 fps | The whole game without rendering errors or hangs, compared with the console |
| 6. Enhancements and release | Resolution, widescreen, higher frame rates, packaging, launcher, Windows | A first release, tested from its own package |

Throughout: Mario Kart Wii leftovers removed, Wiicompiled's fixes merged, CI green.
