# One Off Stax — plan

The units of work, in order. Each is one branch in its own worktree, carried through the `sdlc` skill's phases
(see [CLAUDE.md](CLAUDE.md)), and merged by the owner before the next starts. "Done" is what the unit's
verification shows, not what was written. Where a unit says *measure*, record the number in the unit's PR or
commit message (reported, not pinned in a test); where it says *ask*, stop and ask.

This file says what each unit is. Where a unit stands, what it waits on and the owner's decisions are its issue on the
[STAX board](https://git.tworivers:9443/jeffersonjhunt/-/projects/2).

The spec is [spec.md](spec.md); where this plan and the spec disagree, the spec wins and the plan is fixed. The
platform is the OO-2 under OODOS 2.x, built with the OO-2 SDK (spec, "Rules of the platform").

## B0 — Scaffold

- `Makefile` after oocs's `examples/starter`: `OO2SDK` (the SDK's folder; the version pinned in the README),
  `cl65 -t oodos -O` with warnings as errors, `make` (the bundle `build/STAX.APP`), `make card` (the test
  card: OODOS and a volume, `STAX:`, with the bundle on it), `make run`, `make test`, `make assets` (runs `tools/`), `make clean`.
- `src/stax.c`: checks for the video card (`vid_info`), prints `stax: ready`, and returns 0; prints why on the
  errors stream and returns non-zero without one.
- `test/stax.test`: an `oo2-test` script that boots the card (video card fitted), runs `STAX` and waits for
  `stax: ready` and the end line. The no-video-card path (the errors line and a non-zero end) is a manual check,
  with the owner, in B11: `oo2-mkcard` fits every card a video card, so there is no card flag to drive it.
- Keep `TRADEMARKS.md` (it is there) current if the game comes to carry more of the livery.
- **Done:** `make clean test` passes from a fresh clone with only the SDK installed.

## B1 — Frame and input

- `vid_open`, the `vid_vsync` loop with `tm_ms` catch-up, `in_open` with `INO_TAKE`, the held-action and pressed
  masks from key and gamepad events, DAS/ARR; a debug line of held actions and the frame count on COM1.
- **Measure** a loop's CPU time per frame with nothing drawn, alone and with a background job running.
- **Done:** an `oo2-test` script presses and holds keys (`key`, `usb`) and reads the expected masks on COM1,
  including a tap shorter than a frame.

## B2 — Video foundation

- `tools/mkuisheet.py`: the UI sheet (`STAX.UI`, and `art/ui-sheet.png` to look at), the 16×16 sprite images
  (`STAX.SPR`), the font (`STAX.FNT`) and `src/sheet.h`, all drawn by `tools/ooe_mock640.py`'s code so the game and
  the mockups are one design.
- `render/screen.c`: the surfaces (spec, "Surfaces") and their loads by `vid_fload`, layer 0 and the flip, the draw
  list (apply, flip, replay); the drawing: sheet copies, fills, text, the row shift.
- Draw the play screen's static parts (header, panels, empty well, footer) over a plain backdrop.
- **Measure** a cell copy, a panel, a line of text, a full well shift, a screen's `vid_fload`.
- **Done:** an `oo2-test` script checks pixels of the panels and the well's frame against
  `mockups/png/screen-play.png` (a dozen points across them, each a different colour from its neighbours).

## B3 — Engine core

- Pieces, board, fill counts, RNG and the 7-bag, collision, in plain C. `STAXTEST`, the engine test program, and
  `test/engine.test` (spec, "Engine tests").
- **Done:** the engine tests for pieces, bag/RNG and collision pass.

## B4 — Movement

- Shifts, SRS rotation with the kick tables, gravity (the job table from `tools/gentables.py`), soft and hard drop,
  lock delay with the reset cap, hold.
- **Done:** their engine tests pass.

## B5 — Rules

- Line clears, scoring with the 99,999,999 stop, T-spins, combo, B2B, jobs every 10 lines, overtime and its lock
  delay, block out and lock out. The replay test and its golden checksum.
- **Done:** the engine tests and the replay pass.

## B6 — Play screen

- Full-resolution sprites for the piece and the ghost; locked cells; HUD; HOLD and NEXT; the callout; the flash and
  the row shift; pause; game over's grey and LINE STOP. `STAX -T`.
- **Measure** the worst frame (hard drop, four-line clear, spawn) and the row shift's frames at job 10.
- **Done:** the game tests in spec.md ("Required") pass, except the job card's.

## B7 — Backdrops and jobs

- `tools/mkscreens.py`: `TITLE.SCR`, `CARD01.SCR`–`CARD10.SCR` (full brightness, for the job cards) and
  `BG01.SCR`–`BG10.SCR` (75%, for play) from `art/backdrops/`, raw RGB444.
  The backdrop surface, the job change and the job card as the spec orders them; the title screen.
- **Measure** a backdrop's `vid_fload` time.
- **Done:** a test plays through a job change and checks the card's band over the new backdrop, then the play screen
  over it.

## B8 — Music

- `tools/mksid.py` and `player/`: each song of `tools/stax_album.py` as a two-SID PSID (SID B at `$D420`, marked for
  the 8580) with a 6502 play routine; `JOB01.SID`–`JOB10.SID`. Loading by `snd_fload` (`SOP_TUNE_LOAD`), playing,
  on through a pause, the music volume by `SOP_MIX`, job changes, a tune's stall or end handled.
- **Measure** the play routine's worst frame on the 6510 (about 17,000 cycles is the frame).
- **Done:** for all ten songs, every frame's SID registers from the play routine equal `sidtrack.play()`'s; the
  game's exit line counts each job's tune started.

## B9 — Effects

- `tools/mkbank.py`: `STAX.SFX` (an index, the sixteen samples, the effect table) and `src/sfx.h` from
  `audio/sfx/`. The bank loaded at startup by `snd_fload` a part at a time, played by `SOP_PLAY` at the spec's
  priorities.
- **Done:** a scripted game's exit line counts the effects it should have started; the game runs without a sound
  card (or with `snd_open` refused).

## B10 — Screens and files

- Title menu, settings and key remapping, `SETTINGS.DAT`, `HISCORE.DAT` in the bundle, the countdown, quit and
  restart.
- **Done:** settings and the high score survive a restart in a test; a missing file is handled as the spec says.

## B11 — Acceptance

- The manual checks in spec.md, on the Mac app and the site's OO-2 emulator with `build/stax.img`.
- **Done:** every manual check ticked, with the owner.
