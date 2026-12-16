### What

### Tested
<!-- OS, GPU, what was checked (a boot run and what it reached, a tool's output, a unit test). "Not tested" is a valid answer. -->

### Checklist
<!-- Rules behind each item: https://github.com/adriadam10/twoxy/blob/main/CONTRIBUTING.md -->
- [ ] Based on current `main`; one topic per PR, follow-ups in a new PR
- [ ] No game code, assets or anything generated from the game (`build/` stays out; `tools/git/pre-commit` checks it)
- [ ] Recompilation, not emulation: no PowerPC interpreter or JIT, no GX FIFO emulation below the GX API (graphics go through Aurora)
- [ ] Code taken from another project names it with its license (GPL-3.0-compatible only; GPL-2.0-only projects such as Dolphin give ideas, not code), in the code and in [docs/project/research.md](https://github.com/adriadam10/twoxy/blob/main/docs/project/research.md#sources)
- [ ] Natives added or moved: `tools/symbols/check_natives.py` passes (each sits on the SB4E01 function it names)
- [ ] Every folder's README updated
- [ ] AI-assisted: <!-- yes / no -->
