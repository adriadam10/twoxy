# build

| File | What it is |
|---|---|
| `build.sh` | Super Mario Galaxy 2 from the extracted disc to an executable: translate, data initializer, build shards, CMake with ccache and lld; writes `build/compile_commands.json` (runtime only) for clangd |
| `recomplauncher.json` | Draft manifest for [RecompLauncher](https://github.com/elripalda/RecompLauncher): the disc it takes (checked by its ID, `SB4E01`), the program, the setup step and where saves and logs live. Not shipped yet: there are no release packages and no `setup/prepare` until the game runs |
| `local-build.sh` | Wiicompiled's Mario Kart Wii pipeline (Retro Rewind, launcher identities), kept as reference until `build.sh` covers what SMG2 needs |
