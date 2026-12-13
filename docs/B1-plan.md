# B1 — Frame and input (plan)

Tier `undeployed`, class `behaviour`. One branch (`feat/b1-frame-input`), one worktree
(`stax.worktrees/b1-frame-input`), one gate at the end (`make clean test` + fault injection), one adversarial
review round. Builds on B0's scaffold (B0 must be merged first, or this branch is cut from `feat/b0-scaffold`).

## What B1 is

The game's frame loop and input. Everything later (B2's drawing, B3's engine, B6's play screen) runs inside this
loop and reads input from this queue. B1 adds no game content: no board, no pieces, no drawing — it is the tick and
the hands.

## Files

- **`src/stax.c`** — replaces B0's one-shot. Owns the `main` loop: `in_open(INK_KEY|INK_GAME, INO_TAKE)`, then a
  loop of (drain input into the held/pressed masks) → (print the debug line) → `vid_vsync()`. Exits on the quit
  key.
- **`src/engine.c` / `src/engine.h`** — the frame and input state, in plain C, testable without the card:
  - the held-action and pressed-action masks (bit per action),
  - DAS (delayed auto-shift) and ARR (auto-repeat rate) for held move/soft keys,
  - the frame counter,
  - `tm_ms` catch-up: if a frame took longer than a vsync, the next tick's elapsed time is clamped so a slow frame
    does not drop the held-key repeat into a burst.
  - A `engine_tick(ms_elapsed)` entry that advances DAS/ARR, bumps the frame count, and returns the pressed actions
    for this frame (cleared after the read). No OODOS calls here, so `test/engine.test` (from B3) can unit-test the
    masks and the repeat without the emulator.
- **`src/input.c` / `src/input.h`** — the bridge from `in_read`'s events to the masks: key down/up → held bit,
  key down → pressed bit; `ch` (the character) and `code` (the HID usage) both mapped to actions. No game logic.
- **`test/stax.test`** — extended: boots the card, runs `STAX`, then `key`/`usb` presses and holds keys and reads
  the expected masks on COM1, including a tap shorter than a frame.
- **`Makefile`** — `SRC` becomes `src/stax.c src/engine.c src/input.c`; `test/stax.test` stays.
- **`docs/B1-plan.md`** — this file; its questions and your answers below.

## The actions (initial set, Q1)

`stax: ready` still prints on start. On each frame, `stax: f<N> held=<HEX> pressed=<HEX>` on COM1, where `N` is the
frame count and the masks are hex (e.g. `held=0003 pressed=0001`). Quit is `esc`.

| action | key (Q2) | bit |
| --- | --- | --- |
| left | left arrow | 0x01 |
| right | right arrow | 0x02 |
| down | down arrow | 0x04 |
| rotate cw | `x` | 0x08 |
| rotate ccw | `z` | 0x10 |
| hard drop | ` ` (space) | 0x20 |
| hold | `c` | 0x40 |
| pause | `p` | 0x80 |
| quit | `esc` | 0x100 |

DAS/ARR (Q3): held left/right/down repeat. DAS = 170 ms before the first repeat, ARR = 40 ms between repeats.
These are the conventional Tetris values; the spec's "DAS/ARR" in B1's bullet is satisfied by these. Tunable as
constants at the top of `engine.c`.

## The frame loop

```
tm = tm_ms()
loop:
    drain in_read (non-blocking) -> update held and pressed masks via input.c
    engine_tick(min(now - tm, FRAME_MS))   // clamp so a slow frame doesn't burst repeats
    printf("stax: f%d held=%04x pressed=%04x\n", frame, held, pressed)
    if quit pressed: break
    vid_vsync()                            // wait for the next vsync
    tm = tm_ms()
```

`FRAME_MS` is `1000/60` (≈16.67 ms). The clamp in `engine_tick` is the `tm_ms` catch-up the plan bullet names.

## Measure (the plan's "Measure" bullet)

A loop's CPU time per frame, measured with `tm_ms` around the tick with nothing drawn, reported (not pinned) in the
transcript: alone, and once with a background job (`os_spawn` a trivial sleeper) running. A measurement is a record,
not a guard (the SDLC rule), so it is printed, not asserted.

### Measured (2026-12-12, OO-2 SDK 0.1.0, OODOS emulator, 10.23 MHz W65C816S)

Method: `measure.c` (temporary, run on the card via `make measure`). `tm_ms` has 10 ms tick granularity, so
sub-millisecond operations are timed in batches of 100 and divided.

| Operation | Result |
|---|---|
| Frame loop with `vid_vsync` (60 frames) | 990 ms → **16 ms/frame** (vsync-bound) |
| `engine_tick` alone, no vsync (1000 iters) | 910 µs avg |

The frame loop is vsync-bound at 16 ms/frame (the emulated 60 Hz period). The engine tick itself costs ≈910 µs
(≈5.5% of a frame), leaving ≈15.7 ms of headroom for drawing before the frame budget is exceeded.

The background-job measurement was not taken: the card has no idle/sleep program to `proc_start`, and
`proc_start`-ing MEASURE itself fails immediately on `vid_open` (the display is already held). The tick-only
number (910 µs) is the relevant figure for B6's worst-frame budget: it is the CPU cost of the engine per frame
when no video operations are running.

## Done (the plan's "Done" bullet)

`make clean test` passes: `test/stax.test` boots the card, runs `STAX`, presses and holds keys (`key`, `usb`) and
reads the expected masks on COM1, including a tap shorter than a frame. Fault injection: change one key's action bit
and confirm the test catches it; restore and confirm it passes. The measurement is printed.

## Risks

- **`INO_TAKE` and the shell:** `in_open(INK_KEY|INO_TAKE)` takes the USB keyboard from the console, so the shell's
  prompt is no longer readable while the game runs. The test starts the game with `usb STAX\r` (the shell reads it
  before the game opens input), then drives keys with `key`/`usb`. On exit the keyboard returns to the shell.
- **Headless speed:** `oo2-test` runs "as fast as it can" unless `--fast` is off, so vsync is emulated; `tm_ms`
  still advances by the emulated frame time, which is what the catch-up clamp is measured against.
- **Tap shorter than a frame:** the test sends a key down and up within one emulated frame; the engine must record
  it in `pressed` even though no vsync fired between down and up. The non-blocking `in_read` drain each frame is
  what catches it.
- **Engine testability:** `engine.c` has no OODOS calls, so B3's `test/engine.test` can reuse it. If a needed
  `tm_ms` hook leaks into `engine.c`, it gets a function-pointer seam (Q4).

## Questions (numbered, each with a recommendation)

1. **Action set:** the nine actions above (left/right/down, rotate cw/ccw, hard drop, hold, pause, quit). Add, drop,
   or rename any? *Recommendation: keep exactly these; the spec's control set is the standard Tetris one plus
   hold and pause, and quit for the test.*
2. **Key bindings:** arrows + `x`/`z` + space + `c` + `p` + `esc`, as the table. *Recommendation: as the table; it
   is the conventional set and the test drives it by key name.*
3. **DAS/ARR values:** 170 ms DAS, 40 ms ARR. *Recommendation: yes, the conventional values, as constants.*
4. **Engine seam:** give `engine.c` a function-pointer for the clock (`now_ms()`) so B3's `engine.test` can run it
   without the emulator, instead of a global `tm_ms`. *Recommendation: yes, the seam now, so B3 does not have to
   refactor B1.*
5. **Debug line format:** `stax: f<N> held=<HEX> pressed=<HEX>` each frame. *Recommendation: yes; it is the only way
   the test reads the masks on COM1, and it is removed/replaced when B6 adds the real UI.*
6. **Quit key:** `esc`. *Recommendation: yes; the test ends the game with `key esc`.*
7. **B0 dependency:** cut this branch from `feat/b0-scaffold` (B0 not yet merged to main). *Recommendation: yes, cut
   from B0; rebase onto main when B0 is merged.*

**Answers (recorded verbatim):** "as recommended" — all seven taken as recommended: (1) the nine actions, keep
exactly these; (2) arrows + x/z + space + c + p + esc, as the table; (3) DAS 170 ms, ARR 40 ms, as constants;
(4) the `now_ms()` function-pointer seam now; (5) the `stax: f<N> held=<HEX> pressed=<HEX>` debug line each frame,
removed when B6 adds the real UI; (6) quit on `esc`; (7) cut from `feat/b0-scaffold`, rebase onto main when B0
merges.
