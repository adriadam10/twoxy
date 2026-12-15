# build

| File | What it is |
|---|---|
| `build.sh` | Super Mario Galaxy 2 from the extracted disc to an executable: translate, data initializer, build shards, CMake with ccache and lld; writes `build/compile_commands.json` (runtime only) for clangd |
| `local-build.sh` | Wiicompiled's Mario Kart Wii pipeline (Retro Rewind, launcher identities), kept as reference until `build.sh` covers what SMG2 needs |
