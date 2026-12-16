# game

Natives on Super Mario Galaxy 2's own code (not the SDK's, which live in `../hle/`), for testing.

| File | What it is |
|---|---|
| `stage_jump.cpp` | `TWOXY_STAGE=Galaxy[:scenario]`: the file picked on the file select screen enters that stage (`requestChangeStageAfterFileSelect`, 0x804D62C0); unset, the game's own choice, call for call |
