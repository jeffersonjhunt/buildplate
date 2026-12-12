# reference

- [owner-answers-2026-11-20.md](owner-answers-2026-11-20.md): the owner's answers from when the game was for the OO-1
  (driving the USB keyboard from `CcpRig`, `mkasset.py`, effects on the ES5503). Kept for history; the game moved to
  the OO-2 on 2026-12-11 and none of its calls apply. Follow the spec.
- The design document this spec grew from: "One Off Stax for the OO-1 — Implementation Spec"
  (<https://claude.ai/artifact/GF7kAbj5z5XYM21NJLk7cT>). [../spec.md](../spec.md) replaces it; edit the spec here.
- The mockup canvas: <https://claude.ai/artifact/49iQcyFDEBNBNhvGoxN83x> (copied into [../mockups/](../mockups/)).

In the OOCS repos (beside this one in the workspace; read each at its `main`):

| What | Where |
| --- | --- |
| The SDK: install, build, cards, run, test, debug | oocs `docs/oo2-development.md`; the SDK's own `README.txt` |
| A program to copy: Makefile and `oo2-test` script | oocs `examples/starter/` |
| The SDK's pins (oocc, oodos, the kit, the card) | oocs `sdk/pins` |
| Programs, memory, files, input and timing | oodos `docs/oodos2-programmers-guide/` chapters 2, 5 and 7 |
| Video: surfaces, layers, sprites, draw commands, `vid_fload` | the same, chapter 8; oo-2 `hw/design.md`, "Video" |
| Sound: tunes, the sound bank, the mix, events, `snd_fload` | the same, chapter 9; oo-2 `hw/design.md`, "Sound" |
| Every call, and the C wrappers | the same, chapters 3 and 4; the SDK's `include/os.h` |
| Working examples of each group | oodos `test/oo2/progs/` (`vidt.c`, `sndt.c`, `devt.c`) |
| C on OODOS: banks, the stack, code size, assembly | oocc `doc/oodos.md`, `spec/abi-65816.md` |
| How agents work across the OOCS repos | oocs `AGENTS.md` (its testing rules) |
| The OOCS artwork and its rules | oocs `livery/DESIGN.md` |
