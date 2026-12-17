# One Off Stax — specification

**One Off Stax** (`STAX`, tagline STACK FAST) is a single-player falling-block puzzle game for the **OO-2**: a
W65C816S at 10.23 MHz with 16 MB of RAM, running **OODOS 2.x**. It is a C program built with the **OO-2 SDK**
(oocc, the One Off C Compiler), and reaches the screen, the sound card, the keyboard and gamepads, the clock and the
files only through OODOS's calls (`<os.h>`), never by touching hardware. The play follows modern guideline
mechanics: a 7-bag, SRS rotation, hold, a ghost and lock delay. Ten jobs (levels) each have their own backdrop and
their own song, faster every job, then an endless overtime.

Written 2026-11-20 for the OO-1 and moved to the OO-2 on 2026-12-11, built since 2026-12-16 with the **OO-2 SDK 0.2.0** (OODOS 2.9), and first written against SDK 0.1.0 (oocs
`sdk/pins`: oocc `6c7f34cd`, oodos `d8ee0ef3`, kit `oo2/0.12`) and **OODOS 2.7**'s Programmer's Guide (oodos `main`
`0861b88`). The plan is [PLAN.md](PLAN.md); the screens are in [mockups/](mockups/); the art, audio and the scripts
that make them are in [art/](art/), [audio/](audio/) and [tools/](tools/).

**For the coding agent.** This is its own repo, `games/stax`, built with the OO-2 SDK the way oocs's
`examples/starter` is: copy its Makefile and test layout. Read, in this order: oocs's `docs/oo2-development.md` (the
SDK: building, cards, running, testing, debugging), the **OODOS 2.x Programmer's Guide** (oodos
`docs/oodos2-programmers-guide/`: chapter 2 programs and memory, 4 the C wrappers, 5 files, 7 input and timing, 8
video, 9 sound; chapter 3 for each call), oocc's `doc/oodos.md` (C on OODOS: banks, the stack, code size), and oo-2's
`hw/design.md`, "Video" and "Sound", for the cards' commands and records. oodos's `test/oo2/progs/` (`vidt.c`,
`sndt.c`, `devt.c`) are working examples. Where this spec and those books disagree, the books win. Work through
[PLAN.md](PLAN.md)'s units in order, under the `sdlc` skill (see [CLAUDE.md](CLAUDE.md)). If you need something
OODOS doesn't offer, stop and ask the owner rather than reaching for the hardware.

## Goals

- Responsive guideline play locked to the video frame (60 Hz), one logic step a frame.
- A deterministic engine: the same seed and the same per-frame input give the same game.
- An engine in plain C that makes no OODOS call, so it can be tested on its own.
- The look of the mockups, pixel for pixel, and the sound of the reference renders.

## Non-goals (v1)

- Multiplayer, networking, a 40-line sprint mode, the mouse.
- Running beside another program that holds the display or the sound card: the game needs both (see Timing).
- Do **not** use the trademarked name "Tetris", its logo, or official music or art. Every tile, picture, sound and
  tune is original, made by the scripts in [tools/](tools/).

## Rules of the platform

- **C, by the SDK:** `cl65 -t oodos -O`, warnings as errors, linked with `os.lib` last; the SDK pinned by version in
  the README and the Makefile (`OO2SDK`). Assembly only where a measurement says C is too slow, in ca65 for the large
  model, following oocc's `spec/abi-65816.md`.
- **Memory:** pointers are 24 bits and every C object lies within one 64 KB bank; the data segment (constants,
  initialised data and BSS) is at most 65,535 bytes. Large buffers come from `mem_alloc()`. The stack is 4 KB unless
  the link asks (`--stack-size`); ask for what the game measures it needs, and a little more.
- **What OODOS owns:** every device. The game holds the display (`vid_open`), the sound card (`snd_open`) and the
  input device (`in_open`) while it runs; OODOS gives all three back however the program ends, Break and a fault
  included.
- **Files** are OODOS's, by OODOS's paths (`SYSTEM:/...`); the C library's `fopen` works too.
- **No Digital Research, Microsoft or IBM text or code** anywhere in the program or its comments. The OOE and OOCS
  names and logos are One Off Endeavors, LLC's trademarks: [TRADEMARKS.md](TRADEMARKS.md) says so, as the OOCS repos' do.

## Deliverables

| What | Made by | Notes |
| --- | --- | --- |
| `STAX.APP` | the Makefile | a bundle: `COMMAND.816` (the program, `cl65 -t oodos`) and the data files below, run as `STAX` |
| `STAX.UI` | `tools/mkuisheet.py` | the UI sheet, raw RGB444 rows for a 640 × ≤ 180 surface (blocks, the panels' ends, the header's plate and name, a stamp) |
| `STAX.SPR` | `tools/mkuisheet.py` | the sixteen 16×16 4-bit sprite images (eight used), each on a 256-byte boundary, for an I4 image surface |
| `STAX.FNT` | `tools/mkuisheet.py` | the game's face as a 256-character 8×16 font, 4,096 bytes, for `VOP_TEXT` |
| `src/sheet.h` | `tools/mkuisheet.py` | the sheet's coordinates and the sprite images' offsets |
| `TITLE.SCR`, `CARD01.SCR` … `CARD10.SCR`, `BG01.SCR` … `BG10.SCR` | `tools/mkscreens.py` | raw 640×480 RGB444 screens (614,400 bytes): the title's with its plate, each job's at full brightness with the job card's band, and at play brightness |
| `JOB01.SID` … `JOB10.SID` | `tools/mksid.py` + `player/` | two-SID PSID tunes, one per job |
| `STAX.SFX` | `tools/mkbank.py` | the sound bank: the sixteen samples and the effect table, with a small index |
| `HISCORE.DAT`, `SETTINGS.DAT` | the game | in the bundle; absent means defaults |
| `build/STAX.img` | `mkfs.oofs`, `oofs`, `oo2-mkcard` | the test card: the SDK's OODOS card and a 32 MB volume, `STAX:`, holding `STAX.APP` and the test programs. `SYSTEM:` (2 MB) is too small for the bundle |

## Game rules

The rules are normative: where this section and another disagree, this one wins.

### Board

- Playfield is 10 columns × 40 rows. Rows 0–19 are visible; rows 20–39 are a hidden buffer above.
- Coordinates: `x` 0–9 left to right, `y` 0 at the **bottom**, increasing upward. Rendering flips y.
- Each cell is empty or holds a piece type (for color).

### Pieces

Seven tetrominoes, each defined by 4 cell offsets per rotation state (0, R, 2, L) in a 4×4 box (3×3 for J, L, S, T, Z). Use the standard SRS shapes and spawn orientations.

| Piece | Base (RGB444) | Light | Dark | Spawn orientation |
| --- | --- | --- | --- | --- |
| I | `$2CD` | `$8EF` | `$177` | Flat, horizontal |
| O | `$FA0` | `$FE8` | `$950` | 2×2 |
| T | `$A4E` | `$D9F` | `$517` | Flat side down, point up |
| S | `$4C4` | `$AF9` | `$162` | Flat |
| Z | `$F42` | `$F98` | `$821` | Flat |
| J | `$46F` | `$ABF` | `$128` | Flat, nub top-left |
| L | `$C50` | `$FA6` | `$620` | Flat, nub top-right |

- Spawn: piece box centered horizontally (I and O at columns 3–6, others at columns 3–5), bottom of the piece on row 20 (just above the visible field). Immediately attempt to drop one row if the space is free.

### Randomizer

- 7-bag: shuffle all 7 pieces (Fisher–Yates), deal them in order, refill when empty. Pick each index with rejection sampling from PRNG bytes so there is no modulo bias.
- PRNG: 16-bit xorshift (state must never be 0). Seed it at the moment the player presses Start from `tm_ms()`'s low 16 bits mixed with the input event's own `IE_TIME` (force nonzero). After seeding, logic never reads a clock or a device for randomness, and a test seeds it directly.
- Show the next 5 pieces in a preview queue.

### Movement and rotation

- Left / right shift one column if all target cells are empty and in bounds.
- Rotation uses the **Super Rotation System (SRS)** with the standard wall-kick tables: one table for J, L, S, T, Z and a separate table for I. O does not rotate (or rotates in place with no kicks).
- On rotate, try the 5 kick offsets in order; take the first that fits. If none fit, rotation fails silently.
- Include clockwise, counter-clockwise, and 180° rotation (180° uses no kicks in v1, just a fit test).
- The agent must encode the SRS kick tables as data constants and unit-test each entry.

### Gravity and dropping

- All timing is counted in video frames, fixed at **60 Hz** (the OO-2's video card has one output timing, 640×480 at 60 Hz); `FRAME_HZ` is 60.
- Gravity uses an **8.16 fixed-point** rows-per-frame accumulator (3 bytes): add the job's speed every frame; move down one row per whole unit carried. This handles both slow jobs and jobs faster than 1 row per frame.
- Speeds are 10 points taken from the guideline curve (seconds per row = `(0.8 - (L - 1) × 0.007) ^ (L - 1)` at guideline level L), so every job is clearly faster than the last. Generate the table with `tools/gentables.py`; never type it by hand.

  | Job | Guideline level | Frames per row | Rows per second |
  | --- | --- | --- | --- |
  | 1 | 1 | 60 | 1.0 |
  | 2 | 2 | 47.6 | 1.3 |
  | 3 | 3 | 37.1 | 1.6 |
  | 4 | 4 | 28.4 | 2.1 |
  | 5 | 6 | 15.7 | 3.8 |
  | 6 | 8 | 8.1 | 7.4 |
  | 7 | 10 | 3.9 | 15 |
  | 8 | 12 | 1.7 | 35 |
  | 9 | 14 | 0.68 | 88 |
  | 10 and overtime | 15 | 0.42 | 143 |
- Soft drop: 20× current gravity, but no slower than gravity and capped at 1 row per frame unless gravity is already faster. Awards 1 point per row.
- Hard drop: piece moves instantly to the lowest valid position and locks immediately. Awards 2 points per row.
- Ghost piece: show where the piece would land on hard drop.

### Locking

- When the piece cannot move down, start a lock delay of `LOCK_FRAMES` = 30 frames (0.5 s).
- Successful move or rotation resets the lock timer ("move reset"), up to **15 resets per piece**. After 15, the next ground contact locks without delay. The reset counter clears only when the piece reaches a new lowest row.
- On lock: write the 4 cells into the board, clear lines, score, spawn the next piece.

### Hold

- Hold key swaps the active piece with the held piece (or with the next queue piece if hold is empty).
- Held piece returns in spawn orientation. Hold can be used once per piece; it re-enables on lock.

### Line clears

- After lock, remove every full row and shift rows above downward. The 6-frame flash is the renderer's; game logic never waits for it.

### Scoring

Base points are multiplied by the current job number (the job before the clear; in overtime 11, 12, …).

| Action | Points |
| --- | --- |
| Single | 100 × job |
| Double | 300 × job |
| Triple | 500 × job |
| Four lines | 800 × job |
| T-spin (no lines) | 400 × job |
| T-spin single | 800 × job |
| T-spin double | 1200 × job |
| T-spin triple | 1600 × job |
| Back-to-back bonus | × 1.5 on a four-line or T-spin line clear that follows another such clear |
| Combo | 50 × combo count × job (combo counts consecutive locks that clear lines, starting at 0) |
| Perfect clear (board empty after clear) | Optional in v1 |
| Soft drop | 1 per row |
| Hard drop | 2 per row |

**Implementation:** keep the score as an `unsigned long` and lines as an `unsigned`, both saturating: the score stops at 99,999,999 and lines at 9,999, never rolling over. Multiply by the job with the multiplier capped at 99 (the job number shown keeps counting). Back-to-back values (four-line 1200, T-spin single 1200, double 1800, triple 2400) come from their own table instead of computing × 1.5. The HUD converts to digits only when a value changes.

**Score ceiling:** points with no line clear (zero-line T-spins, drop points) are unbounded, so only the 99,999,999 cap limits the score. For reference, line clears alone at the moment the 100th line clears (end of job 10, started at job 1): about 660,000 in theory (every clear a back-to-back T-spin single), about 165,000 for back-to-back four-line clears every time, and 50,000–80,000 for good play, plus combos and drop points.

**T-spin detection (3-corner rule):** the last successful action was a rotation of a T piece (any move down after it, by gravity, soft drop or a hard drop of a row or more, cancels it), and at least 3 of the 4 diagonal corners of the T's 3×3 box are occupied (walls and floor count as occupied). Mini T-spins are out of scope for v1.

### Jobs (levels)

- Levels are **JOBs 1–10**, each with its own backdrop and its own song. Start at job 1 (selectable 1–10 on the title screen).
- The next job starts every **10 lines** (tunable constant `LINES_PER_JOB`, in case it feels rushed).
- **Overtime** after job 10: the game never ends on its own. Speed, backdrop and song stay at job 10's; the job number keeps counting (11, 12, …) and keeps raising the score multiplier; and every 10 lines the lock delay shrinks by 2 frames, from 30 down to a floor of 12.
- The score is 8 digits and **stops at 99,999,999**; it never rolls over. Lines (LAYERS) stop at 9,999.

### Game over

- **Block out:** a newly spawned piece overlaps existing blocks.
- **Lock out:** a piece locks entirely above the visible field (all cells at y ≥ 20).

## Controls and input

Input is OODOS's **input device** (group `$12`, Programmer's Guide chapter 7): the game opens it with `in_open()` for keys, gamepads and the sound card's events, with `INO_TAKE` so typed characters don't also go to the console, and reads every press and release as a 16-byte event with `in_read()`, each stamped in milliseconds. Never read the console (`con_getc`) during play.

The player can change the keys (the KEYS page), not the gamepad's buttons. These are the defaults:

| Action | Keyboard default (HID usage) | Gamepad 0 |
| --- | --- | --- |
| Move left | ← (`$50`) | d-pad left |
| Move right | → (`$4F`) | d-pad right |
| Soft drop | ↓ (`$51`) | d-pad down |
| Hard drop | Space (`$2C`) | d-pad up |
| Rotate clockwise | ↑ (`$52`), X (`$1B`) | button A |
| Rotate counter-clockwise | Z (`$1D`) | button B |
| Rotate 180° | A (`$04`) | — |
| Hold | C (`$06`), Left Shift (`$E1`) | a shoulder button |
| Pause | P (`$13`); Esc (`$29`) always | Start |
| Restart (from pause or game over) | R (`$15`), always | Start, at game over |
| Quit to the shell (from title, pause or game over) | Q (`$14`), always | — |

**The menus' keys are fixed** (the owner, 2026-12-16, stax issue 5): the arrows, Enter (either), Space and Esc work
the menus whatever the player has given the game's actions, and Esc always pauses. The keyboard's own repeat counts in
the menus, for the arrows; never in the game.

**A gamepad in the menus:** the d-pad is the arrows, A is Enter and B is Esc, but that B doesn't pause. Start at the
title starts the job shown, whichever row the cursor is on; in a pause it goes back to the game. A button held doesn't
repeat in the menus. The pad can't be given to an action on the KEYS page, where B cancels. The game reads gamepad 0
only, the first plugged in.

### Reading input (`platform/input.c`)

- Once a frame, read every waiting event (`in_read`, not waiting) and keep a **held** bit for each mapped key and
  gamepad button from its presses and releases (ignore `IEF_REPEAT`: the game does its own repeat). Build a 2-byte
  held-action mask from them, and a pressed-this-frame mask from the presses seen, so a press and release within one
  frame is still a press: a quick tap of rotate is never lost.
- An event with `IEF_LOST` means the queue overflowed: clear every held bit (the player presses again).
- `IEK_SOUND` events go to the sound module (see Sound); other kinds are ignored.
- **DAS** (delayed auto shift): `DAS_FRAMES` = 10 (167 ms) before auto-repeat. **ARR** (auto repeat rate):
  `ARR_FRAMES` = 2; 0 means jump to the wall. Both are the player's to set, on the settings' SPEED page, under their
  full names (DAS 3–18, ARR 0–6 frames).
- When left and right are both held, the most recently pressed one wins. DAS charge carries across piece spawns.
- **Key remapping** stores HID usages, not characters. An action has up to two keys. A key given to one action is taken
  from any other that had it. An action lasts while either of its keys, or the pad's button for it, is down. Every
  action can be left without a key; RESET ALL brings the defaults back.
- **Break** (the USB keyboard's Pause) ends the program, as it ends any; OODOS gives the display, the card and the
  keys back.

## Architecture

Three layers with one-way dependencies: **platform → engine → render**. The engine is plain C that touches only its
own state and makes no OODOS call, so a test program can drive it alone. Only `platform/` and `render/` call OODOS.

### Repo layout

```
CLAUDE.md, README.md     how to work here; what this is
spec.md, PLAN.md         this spec; the units of work
Makefile                 (unit B0) after oocs's examples/starter: OO2SDK, all, card, run, test, clean, assets
src/
  stax.c                 main: open, load, the main loop, a clean exit
  stax.h                 constants, the state, the sheet's coordinates (sheet.h)
  platform/frame.c       the frame clock: vid_vsync, tm_ms, catch-up
  platform/input.c       in_read: keys and gamepad 0 -> held mask, sound events passed on, DAS/ARR
  sound.c                snd_open, the tunes and the sound bank by snd_fload, effects, the mix
  files.c                the bundle's folder, opening and writing its files
  settings.c             the settings and the high score, SETTINGS.DAT and HISCORE.DAT
  menu.c                 the title's menu, the pause's, and the settings' pages
  engine/pieces.c        shape tables
  engine/srs.c           kick tables + rotate
  engine/rng.c           xorshift16 + 7-bag
  engine/board.c         collision, place, line clear
  engine/score.c         score, combo, B2B, T-spin
  engine/game.c          game_step: one frame of logic
  render/screen.c        the surfaces, the draw list, the flip
  render/draw.c          cells, panels, text, the well's row shift, sprites, screens
player/                  (B8) the 6502 PSID play routine, assembled into each JOBnn.SID
test/                    stax.test (oo2-test), the engine test program (STAXTEST), tools' tests
mockups/                 the screens, pixel exact; mockups/README.md indexes them
art/                     source pictures: the ten backdrops and the title
audio/                   reference renders: the ten songs (MP3) and the sixteen effects (WAV)
tools/                   the scripts that made every picture and sound, and those the build adds
reference/               the owner's answers and pointers into the OOCS repos
```

### Memory

Small: the game's state, tables and draw list are a few KB in the data segment. Nothing large passes through main
memory: screens, the sheet, the font, the sprite images, the tunes and the samples go from the card's file system
straight to the cards by `vid_fload` and `snd_fload`.

| Item | Size | Notes |
| --- | --- | --- |
| Board | 640 bytes | 40 rows × 16-byte stride (10 used + 6 pad), `index = y × 16 + x`; 0 empty, 1–7 the piece type |
| Row fill counts | 40 bytes | cells filled a row; a row is full at 10, so line checks never scan cells |
| Piece tables | 224 bytes | 7 pieces × 4 rotations × 4 (dx, dy), signed bytes |
| SRS kick tables | 160 bytes | 2 tables × 8 transitions × 5 tests × (dx, dy) |
| Game state | ~80 bytes | below |
| Draw list | ≤ 2 KB | the frame's draw commands, replayed on the other screen (see Video) |
| Input events | 16 × 16 bytes | one `in_read` a frame |

### Game state fields

| Field | Meaning |
| --- | --- |
| `act_type`, `act_rot`, `act_x`, `act_y` | active piece (x, y signed; y up from the bottom) |
| `lock_timer`, `lock_resets`, `lowest_y` | lock delay; `lock_timer` `0xFF` when not grounded |
| `last_was_rot`, `last_kick` | T-spin detection |
| `grav_accum` | 8.16 fixed point, in an `unsigned long` |
| `hold`, `hold_used` | `hold` 0 when empty |
| `queue[6]`, `bag[7]`, `bag_left` | next pieces and the current bag |
| `rng` | xorshift16 |
| `score`, `lines`, `job`, `lock_frames` | `job` counts on past 10 in overtime |
| `combo`, `b2b` | `combo` −1 means none |
| `status` | title / jobcard / countdown / playing / paused / over |
| `events` | flags `game_step` sets this frame: lock, clear count, T-spin, B2B, new job, game over, hold, hard drop |

### Engine API

- `game_init(job, seed)`: clears the board, fills the bag and the queue.
- `game_step(held, pressed)`: the held-action and pressed-this-frame masks. Runs one frame: input, then gravity, then
  lock delay. Sets `events` and marks dirty rows.
- Render and sound read `events` and the state fields above, nothing else of the engine's.

### Timing and the main loop

- **The frame clock is the video card's.** OODOS gives a program no vertical-blank interrupt; `vid_vsync()` returns at
  the start of the next vertical blank (60 Hz), giving the CPU to other programs meanwhile. The game calls it once a
  loop. `tm_ms()` is the clock for catch-up: frames due = elapsed ms × 60 / 1000.
- **Startup:** `vid_info` and `snd_info` (no video card: print why and exit; no sound card: run silent); find the
  bundle's folder (see Files); `vid_open`, `snd_open`, `in_open(keys | pads | sound, INO_TAKE)`; allocate and load the
  surfaces (see Video); load the sound bank; read the settings and the high score; print `stax: ready`; start the
  title.
- **Main loop:** apply the frame's draw list to the back screen → set layer 0 to it (`vid_layer`, which takes effect at
  the next vertical blank) if anything was drawn → `vid_vsync()` → write the sprite entries (`vid_sprites`) → read
  input (`in_read`, not waiting) → `game_step` → effects → replay last frame's list on the new back screen. If
  `tm_ms()` says frames were missed, run `game_step` again with the same input, up to 3 catch-up steps, so the speed
  stays tied to real time.
- **Sharing the CPU.** OODOS 2.x runs other programs beside the game in time slices (10 ms, the foreground getting
  two to a background program's one). The game is the foreground and waits in `vid_vsync`, so a background job costs
  it only its slices; a frame's logic never needs `proc_hold`. Measure a frame's work in B1 with nothing else
  running, and report it.
- **Frame budget:** about 170,000 CPU cycles a frame at 10.23 MHz. Drawing is the card's: the CPU only sends
  commands. `game_step`'s worst case should stay under 20,000 cycles.
- **Exit** (Quit, a fatal error): `snd_close`, `vid_close`, `in_close`, print `stax: ended, score N, effects E, refused R, tunes T`, return 0.
  OODOS does the same if the program ends any other way, so a crash still leaves a usable console.

### State flow

`title` ⇄ `settings` ⇄ `paused`; `title` → `jobcard` (2 s) → `countdown` (3 s) → `playing` ⇄ `paused`; `playing` → `jobcard` at each new job up to
10; `playing` → `over` on block out or lock out; `over` or `paused` → `title` on Restart; the settings go back to where they were opened; Quit from `title`,
`paused` or `over` returns to the shell. Pause pressed as a job changes, before its card is up, is kept:
the card then goes to `paused`, not to the countdown.

## Video

The screen is **one direct 640 layer, double-buffered**: layer 0 of type `VLT_DIRECT640`, reading one of two
640×480 `VFMT_RGB444` surfaces, a `$0RGB` word a pixel, bit 15 transparent; layer 1 off. The flip is `vid_layer`
naming the other surface, which takes effect at the next vertical blank. The falling piece and its ghost are
**full-resolution sprites**, so a move or a rotation changes only the sprite entries, never a screen. All drawing is
the card's own commands (`vid_draw`): the game writes no pixel itself.

### What the card gives (Programmer's Guide chapter 8; oo-2 `hw/design.md`, "Video")

- **Surfaces** (`vid_alloc`): a width, a height and a format, in the card's 8 MB of memory (`vid_info`'s `VIN_FREE`
  says what is free; never assume). 32 at once across every program. A surface is the program's, freed at its end.
- **Commands** (`vid_draw`), run by the card in order: `VOP_FILL` (a rectangle, one pixel value), `VOP_COPY` (a
  rectangle from one surface to another of the same format, overlaps handled), `VOP_BLIT` (a copy with a colour key or
  AND/OR/XOR), `VOP_TEXT` (8-pixel-wide glyphs from a font surface, with a transparent background by flag),
  `VOP_VSYNC`. Each call returns when the card has done it.
- **`vid_fload`** loads an open file's bytes straight into a surface, the file read a piece at a time and moved to the
  card by DMA: a screen never passes through the program's memory.
- **Sprites:** 64 entries in the program's own table (`vid_sprites`, 8 bytes each in the card's layout), images from
  one image surface (`vid_display`'s `VDB_SPRIMG`), 8/16/32/64 pixels, 4 or 8 bits, palette-indexed (the program's
  palette, `vid_palset`), depth 0–3. With `VDF_FULL` on and an entry's byte 3 bit 7 set, a sprite is full resolution:
  1 × 1 pixels at a 640×480 position. Over a direct 640 layer 0, depth 2 and 3 draw in front; use depth 3.
- **The aperture** (512 KB) can't hold a direct 640 screen; the game doesn't use it.
- **Costs:** measure in B2 and record them: a 16×16 `VOP_COPY`, a panel, a line of `VOP_TEXT`, the well's row shift,
  a `vid_fload` of a full screen.

### Surfaces

| Surface | Format, size | Loaded from |
| --- | --- | --- |
| Screen A, screen B | RGB444, 640×480 (600 KB each) | drawn |
| Backdrop | RGB444, 640×480 | `TITLE.SCR`, the job's `CARDnn.SCR`, then its `BGnn.SCR`, by `vid_fload` |
| UI sheet | RGB444, 640 × ≤ 180 | `STAX.UI` by `vid_fload` |
| Font | as `VOP_TEXT` takes it: 4,096 bytes | `STAX.FNT` by `vid_fload` |
| Sprite images | I4, 16 images on 256-byte boundaries | `STAX.SPR` by `vid_fload` |

About 2.1 MB in all. The backdrop surface holds the current job's picture, so anything that uncovers the backdrop
(the callout box going, the job card's band) is one `VOP_COPY` from it.

### The double buffer and the draw list

Every change to the picture is a **draw command** appended to the frame's list. Each frame the loop sends the new list
for the back screen, flips, then replays the same list on the other screen (now the back) before the next frame's
commands, so both screens always converge to the same picture. Commands are never reordered or dropped; a list too
long for the frame continues in the next, in order, and the flip waits until a frame's list is fully sent, so a
half-drawn frame is never shown. Frames with nothing drawn skip the flip and just wait in `vid_vsync`.

### Drawing

- **Cells and sheet pieces:** one `VOP_COPY` from the UI sheet each.
- **Fills:** `VOP_FILL` with an RGB444 word.
- **Text:** the game's face is a 5×7 design drawn 2× in a 16×16 cell. `STAX.FNT` holds it as 8×16 glyphs, each
  character as two glyphs (its left and right halves); draw with `VOP_TEXT`, height 16, transparent background, in
  an RGB444 foreground. The 2× title name and the stamps are pictures on the sheet, not text.
- **The well's rows** after a line clear: one `VOP_COPY` of the well above the cleared rows, down by 16 × n pixels
  (the card handles the overlap), then the empty-row strip from the sheet into the top n rows.

### The UI sheet (`STAX.UI`)

A 640 × ≤ 180 RGB444 picture, `art/ui-sheet.png`, drawn by `tools/mkuisheet.py` from the mockup generator's code
(unit B2) and written as raw rows. It holds, at coordinates `tools/mkuisheet.py` also writes to `src/sheet.h`:

- the seven block cells, a grey block, the flash cell, the empty well cell and the hidden-sliver cell, 16×16 each;
- the empty well row (160×16) for clears and pause;
- the tops and bottoms of the panels', the well's and the LINE STOP box's frames, with their rounded corners; what
  lies outside the corners is `$F0F`, the colour key they are drawn with (`VOP_BLIT`), so the backdrop shows there;
- the OOCS livery's OO-2 plate (the 24 px retro icon) and ONE OFF STAX at 2× for the header, and the NEW HI SHIFT
  stamp. The title's plate, name and stamp are in `TITLE.SCR`.

### Blocks and sprites

- A block is a **16×16 design**, drawn one to one (`block_cells()` in `tools/ooe_mock640.py`): a 1-pixel light edge
  and a highlight inside it top-left, a 1-pixel dark edge and a shade inside it bottom-right, an upper and a lower
  face split on the diagonal, a white glint. Locked blocks are the same design copied from the sheet, so a piece
  looks the same falling and locked.
- Sprites 0–3: the active piece, one 16×16 4-bit image a block, full resolution, depth 3, the palette offset of its
  piece (a 16-colour group each: 1 light, 2 highlight, 3 upper face, 4 lower face, 5 shade, 6 dark, 7 white).
  Sprites 4–7: the ghost, the 16×16 dotted-edge image, same group. Positions are screen pixels: a cell at well
  column c, visible row r is at (240 + 16c, 96 + 16r), a cell of the hidden row just above at y 80.
- `vid_display` once: sprites on, `VDF_FULL`, the image surface. Each frame, one `vid_sprites` for entries 0–7. Hide
  with depth 0.

### Screen layout (pixels; a cell is 16×16, the grid 40×30)

| Part | Where | Contents |
| --- | --- | --- |
| Header | y 0–31 | the OO-2 plate (24 px), ONE OFF STAX, HI and the high score |
| Well | frame (224,64)–(415,431); playfield (240,96)–(399,415); sliver y 80–95 | 10 × 20 cells; the sliver shows the hidden row just above |
| HOLD | (32,80)–(207,159) | the held piece |
| SHIFT | (32,176)–(207,367) | OUTPUT (score), JOB, LAYERS (lines) |
| Callout | (32,384)–(207,431) | action text, only while it shows |
| NEXT | (432,80)–(607,351) | five pieces in 64×32 slots from y 96, 48 apart |
| Footer | y 448–479 | key hints |
| Backdrop | everywhere else | the job's picture |

Colours (RGB444): panel `$111`, well `$211`, grid dot `$322`, frame line `$443`, label `$998`, text `$EDD`, accent
`$C50`, value `$FA0`, alert `$F42`, flash `$FFF`. The pieces are in Game rules. [mockups/](mockups/) has every screen
pixel for pixel, with its coordinates and colours.

### Drawing rules

- On lock: the piece's 4 cells. On line clear: the flash (the cleared rows filled `$FFF`) for 6 frames, then the row
  shift. Logic never waits for either.
- HUD: redraw OUTPUT, JOB and LAYERS only when `events` says they changed. The header's HI is the best score there is,
  the game's own once it is past it.
- Callout ("TRIPLE", "T-SPIN DOUBLE", "QUAD B2B", "COMBO 3") cleared after 60 frames.
- Pause (the owner, 2026-12-16, stax issue 10): the job's dimmed picture fills the screen, with LINE HOLD and the keys
  over it. The panels, the well and the sprites are not shown (no pause-scumming). A resume's countdown has the play
  screen with the well, HOLD and NEXT empty; they are back when play starts.
- Game over: the stack turns grey a row every 2 frames from the bottom (grey cells from the sheet), then the LINE
  STOP box.

### Screens

| Screen | Contents |
| --- | --- |
| Title | `TITLE.SCR` (the grid horizon at full brightness), the title plate: the OO-2 plate (48 px), ONE OFF, STAX, the STACK FAST stamp; menu START JOB, JOB 01–10 (left and right choose; Enter starts there), SETTINGS, QUIT; HI SHIFT |
| Job card | the job's backdrop with a band (y 340–431): JOB and its number, the song's title, the backdrop's name, the speed; 120 frames, any key skips |
| Countdown | 3-2-1 over the well, 60 frames each; also after resume |
| Pause (LINE HOLD) | as Drawing rules; RESUME, RESTART, SETTINGS, QUIT |
| Game over (LINE STOP) | box (212,148)–(427,340): OUTPUT, JOB, LAYERS, NEW HI SHIFT if earned; R restart, Q quit, once the box is up |
| Settings | from the title or the pause: GHOST, MUSIC, MUSIC VOL, EFFECTS, EFFECT VOL, MASTER VOL, BACKDROPS, SPEED, KEYS. A change counts at once; Esc goes back, and saves `SETTINGS.DAT` if anything changed |
| Settings: SPEED | DELAYED AUTO SHIFT and AUTO REPEAT RATE, in frames, and what the selected one means |
| Settings: KEYS | the nine actions with their two keys, and RESET ALL. Enter, then the key to give; Delete or Backspace clears; Esc cancels |

BACKDROPS OFF puts a plain `$111` screen behind play and the pause; the title and the job cards keep their pictures
(the owner, 2026-12-16, stax issue 5).

### Art direction

- **The name:** One Off Stax. STAX is said "stacks"; ONE OFF is the maker's name, the same as the One Off machines'. The title
  sets ONE OFF small over a big amber STAX; the header spells it out at text size.
- **The OOCS livery:** the OO-2 plate from oocs's `livery/`, used as it is (`livery/DESIGN.md`): the 48 px PNG on the
  title, the 24 px retro icon in the header and on the job card, copied into [art/livery/](art/livery/); its pixels
  taken to RGB444 exactly, never redrawn, recoloured or scaled. It is all rights reserved, carried here as a One Off
  project's own ([TRADEMARKS.md](TRADEMARKS.md)).
- **Colours:** the UI's from the OOE site, rounded to 12 bits; the red rubber stamp from the OO-1 boot splash's VINTAGE FAST, used only for the
  tagline and NEW HI SHIFT.
- **Mid-80s:** one monoline face with cut corners, all caps; thin rounded 1-pixel frames with the label cut into the
  top edge; 4×4 ordered dither instead of smooth gradients; nothing anti-aliased.
- **Shop-floor words:** SHIFT, OUTPUT, JOB, LAYERS, LINE HOLD, LINE STOP, HI SHIFT.

## Jobs: backdrops and songs

Each job has its own backdrop and song; overtime keeps job 10's.

| Job | Song | Style | BPM | Key | Backdrop |
| --- | --- | --- | --- | --- | --- |
| 1 | First Shift | bright synthpop: octave bass, bell arpeggios, echoing lead | 116 | A minor | Moonbase |
| 2 | Warm-Up | filtered French house: pumping chord loop under a sweeping filter | 120 | D minor | Gas giant |
| 3 | Conveyor | industrial synthpop: 16th sequencer bass, metal percussion, brass stabs | 122 | E minor | Orbital station |
| 4 | Night Shift | melancholic synth drive: pulsing bass, slow pads, glassy bells | 124 | C minor | Ice planet aurora |
| 5 | Overclock | robot rock: hard-sync riff, filter "vocoder" call and response | 126 | G minor | Orbital shipyard |
| 6 | Hot Bed | disco house: octave-bounce bass, pumping stabs, twin arpeggio solo | 128 | F♯ minor | Twin-sun desert |
| 7 | Toolpath | dark digital epic: 16th saw arpeggio, resonant sweep, power stabs | 132 | B minor | Derelict freighter |
| 8 | Spindle Speed | swung bluesy stomp: claps, pentatonic riff, gritty sync lead | 136 | C♯ minor | Neon city |
| 9 | Thermal Runaway | acid house: squelching resonant bass with slides and accents, risers | 142 | E♭ minor | Grid horizon |
| 10 | Max Feed Rate | anthem finale: racing arpeggios, soaring lead, key change at the end | 150 | F minor | Black hole |

### Backdrops

- Masters are `art/backdrops/*.png`, 640×480 RGB444 with 4×4 ordered dither, drawn by `tools/ooe_mock640.py` and
  `tools/stax_backdrops.py` (seeded, so they rebuild the same). The build (`tools/mkscreens.py`, unit B7) writes each
  job's at full brightness as `CARDnn.SCR` (for its job card) and at play brightness (75%) as `BGnn.SCR`, and the
  grid horizon at full brightness as `TITLE.SCR`: raw
  RGB444 words, row after row, no header, as `vid_fload` puts them into a 640×480 RGB444 surface.
- **The job card shows the backdrop at full brightness;** play shows it dimmed to 75%. The card's commands can't
  dim a picture, so each job has both files.
- **Job change:** the last line of a job clears; gravity stops. `vid_fload` the new `CARDnn.SCR` into the backdrop
  surface (the old picture stays up meanwhile), `VOP_COPY` it whole to the back screen (the band is in the
  picture) and flip. Start the new song. While the card shows, `vid_fload` the job's `BGnn.SCR` into the backdrop surface,
  then draw the play screen (the dimmed backdrop, panels, well, HUD, previews) on the other screen. The card stays
  up its 120 frames, or until a key once the play screen is ready; then flip to it and copy it back over the card's
  screen, so both are the play screen again. Then the countdown. Measure both loads in B7.
- The title's screen, ten cards and ten backdrops are 21 × 614,400 bytes, about 12.9 MB, in the bundle.

### Songs

- `JOB01.SID` … `JOB10.SID`: two-SID PSID tunes (SID B at `$D420`), NTSC, a play call each 1/60 s (timed by the CIA: the frame interrupt comes 59.8 times a second). The song data
  is `tools/stax_album.py`, played by `tools/sidtrack.py`, a two-SID tracker whose `play(song)` returns every frame's
  register writes; the renders in [audio/songs/](audio/songs/) are those writes through two reSIDfp 8580s. The card's
  6510 sees SID B at `$D420` when the header names it, as it does here.
- **Native files** (the owner, 2026-12-16): music is handed to the sound card in its own format, and the card plays it.
  The game decodes nothing. Ours are standard `.sid` files, which any SID player can play.
- `tools/mksid.py` makes them: the register writes of `sidtrack.play()`, packed, after a play routine in 6502
  (`player/player.s`, the SDK's ca65) that writes them again. Each voice, and each chip's filter and volume, is a
  stream of frames; frames written out before are copied from there. The play routine's head gives the format.
- **The loop** (the owner, 2026-12-16): at its end a song goes on from the end of its intro, without a gap. The intro
  is heard once, when the job starts.
- **The tests:** `make sidtest` runs each tune's own code on a 6502 for the whole song and its loop, and compares every
  frame's registers with the tracker's, and the order of the control and envelope writes within a frame (a gate that
  goes off and on in one frame strikes a note, and the last values alone don't show it). `test/sid.test` compares them
  at some moments on the card itself.
- The tracker's techniques, all of which the tunes have: hard restart; hard sync and ring
  modulation against a silent partner voice; a per-note resonant filter envelope with slides and accents (acid); a
  filter "vocoder" (band-pass cutoff stepped a note); per-section filter ramps and LFOs; volume pumping on the beat;
  chord arpeggios at 1 or 2 frames a tone, or a tone a 16th; vibrato; pulse-width modulation; swing; echo voices;
  and drum kits as per-frame waveform and pitch recipes.
- The play routine runs on the card's 6510 at a C64's speed (NTSC, about 1.02 MHz): 17,045 cycles a frame. The songs'
  longest call takes about 2,100.
- **The chips' model:** the card sets the SIDs' model for each tune from the `.sid` header (the flags word's SID
  model bits, for both chips). `mksid.py` marks every tune as written for the 8580, the chip the renders use.

## Sound

The OO-2's sound card (Programmer's Guide chapter 9; oo-2 `hw/design.md`, "Sound"): two SIDs, its own 6510 for
`.sid` tunes, an ES5503 for samples, and an 8 MB store, run by its firmware. The game holds it (`snd_open`) while it
runs, and **every file goes from the disk straight into the card's store** by `snd_fload`: OODOS reads it a piece
at a time and moves each piece by DMA, so no tune or sample passes through the game's memory. Once a tune or an
effect starts, the card plays it at no cost to the 65816. OODOS frees everything the game loaded when it ends.

- **Music:** for each job, open `JOBnn.SID` and `snd_fload` it with `SOP_TUNE_LOAD`: the card checks the header and
  returns the tune's handle (its songs and clock in the result). Play with `snd_cmd(SOP_TUNE_PLAY)`: the tune, song
  0, its own clock, length 0 (until stopped). A two-SID tune takes both SIDs. All ten are loaded at startup (about
  140 KB). A job's song starts when its card comes up; overtime keeps the tenth's.
- **Pause:** the song plays on, through the pause and after it (the owner, 2026-12-16, stax issue 10).
  `SOP_TUNE_STOP` on game over.
- **The title** plays one of the ten at random, looped, until a game starts, through the settings opened from there too
  (the owner, 2026-12-16, stax issue 5).
- **Volumes:** three in the settings, 0–10 each, 2 dB a step and 0 silent (stax issue 13). MUSIC VOL sets `SOP_MIX` for
  source 0 (tunes), down from the song's own level; EFFECT VOL sets it for source 2 (samples), down from 255; MASTER
  VOL sets `SOP_VOLUME`, all of it. The defaults are 7, 7 and 10. The songs' levels (`src/songlevel.h`, by `tools/songlevels.py`, from
  each one's loudness) make them as loud as each other, so that the effects stand out alike in every job. They stop
  there because the effects are quiet beside them: a voice of the ES5503 peaks about
  20 dB below a song at 255. The EQ's preamp turns the whole mix up by 12 dB, the most it has (`SOP_EQ`, its bands flat), which
  makes up for the 6 dB the effects' default 7 takes off and leaves the player room to turn them up; OODOS turns it off
  when the game gives the card back. MUSIC OFF stops the tune, and ON starts it again from its beginning; EFFECTS OFF
  plays none.
- **The sound bank** for the effects, loaded once at startup:
  1. `STAX.SFX` begins with an index (each sample's offset and length, the effect table's offset and length;
     `tools/mkbank.py`, unit B9, writes it and `src/sfx.h`). Read the index with `fs_read`, then for each sample seek
     to it and `snd_fload` its length with `SOP_SAMPLE_LOAD` (8-bit unsigned, 20,000 Hz, no loop; flags 0, so a
     `$00` byte becomes `$01`). The effect table goes last, from memory, with `SOP_EFFECT_LOAD` (4, below).
  2. **The effect table** has one sample effect a kind (kind 1: the sample's handle, rate 0 for its own, one-shot,
     attack 0, hold 0 to the sample's end, release a few ms), effects 0–15 in the order below.
  3. **Play** with `snd_cmd(SOP_PLAY)`: the effect, volume 255, a priority 0–3, no pitch offset, chip 2 (the
     ES5503: a two-SID tune holds both SIDs). The card hands out a voice and, when all are busy, takes one of a lower
     priority, never a higher. The game's priorities: line stop 3; quad, T-spin and new job 2; clears, lock, hard
     drop, count and go 1; rotate, hold, move and the menu's 0. At most one new effect a frame, the highest first. A
     refused play is dropped: an effect is never worth a wait. Each effect is played **twice at once**, at pan 0 and at
     pan 255: 6 dB louder than one voice in the middle, which gives each ear half. It counts as one.
  4. **The table's handles:** the card chooses each sample's handle as it is loaded, so the file's table names the
     samples 0–15, and the game reads the table, puts the handles in and gives it to the card from memory.
  5. **When:** a step's effect is the most important thing it did (line stop, T-spin, a clear, hard drop, lock, hold,
     rotate, move). "New job" plays when the line's flash is over and the next card starts to load, so that it covers
     neither the clear's own effect nor the new song's start; overtime has no cards, so a job change there is silent.
     "Menu select" plays at a start and a restart.
- **Effects:** move, rotate, hold, hard drop, lock, single, double, triple, quad, T-spin, new job, line stop, count,
  go, menu move, menu select ([audio/sfx/](audio/sfx/), made by `tools/stax_sfx.py`: 8-bit unsigned at 20,000 Hz,
  112 KB in all). The countdown is "count" three times and "go".
- **The card's events** come through the input queue as `IEK_SOUND` (the game holds both the card and the input
  device, with `INK_SOUND` on). `SEV_TUNE_ENDED`, `SEV_TUNE_STALL` or `SEV_TUNE_JAM` on a song: start it again once;
  a second failure leaves the job silent. The voice events need nothing.
- **Count what plays** for the tests (sound can't be checked by `oo2-test`): the effects started and refused, the
  tunes started, printed at exit (see Testing). `test/sfx.test` plays the sixteen effects on the card itself, and
  checks that each is heard, how long it lasts, its priority, and that each volume at 0 silences its own only.
- **Don'ts:** no streams, no MODs, no note-block music, no SID effects, no `SOP_BEEP`.

## Files

- **The bundle's folder.** `STAX.APP` holds the program and its data. At startup the game finds it as EDIT finds
  its own: `STAX.APP` in the current folder if there is one, otherwise `SYSTEM:/System/Commands/STAX.APP`; every data
  file is opened by its path there. Installing the game is copying the bundle: nothing is kept outside it.
- Screens, the sheet, the font and the sprite images by `vid_fload`; tunes and the sound bank by `snd_fload`; each
  file opened with `fs_open` and closed after its load.
- Missing or bad `STAX.UI`, `STAX.FNT`, `STAX.SPR` or `TITLE.SCR`: give the display back, print one line on the
  errors stream (`con_eputs`), exit with a non-zero code. A missing or short backdrop: a plain `$111` screen. A missing
  `.SID` or `STAX.SFX`: no music or no effects.
- `HISCORE.DAT` (the top score) and `SETTINGS.DAT` (one record), in the bundle, read at startup and written on
  change; a write that fails is reported once on the errors stream (`stax: can't save HISCORE.DAT`) and play goes on.
  - **The form of both:** `S`, then `S` (settings) or `H` (high score), a version (1), the length of the body, the body,
    and two checksum bytes. The settings' body is `struct settings` (`src/settings.h`), all bytes; the high score's is 4
    bytes, low first. A file that is missing, short, too long or damaged, or that holds a value the game can't, counts as
    missing: the defaults, or no high score. So a save cut off by the power or by Break, in the second or less it takes,
    loses the old one too.
  - **The high score** (the owner, 2026-12-16, stax issue 5) is one for all the starting jobs. A game counts however it
    ends: over, restarted or quit partway. Break ends the program at once, and that game's score isn't kept.

## Testing and acceptance

The OO-2 is emulated, so **the emulator is the target**: the SDK's `oo2-test` boots a card headless and follows a
script. The game is done when the engine tests and the game's `oo2-test` scripts pass, the build has no warnings,
the music's register test passes for all ten songs, and the manual checks below pass. Test in proportion: the cases
below, each once; no pinned sizes, counts or times (a measurement is reported, not pinned).

### Engine tests

`STAXTEST`, a second program built from the engine's sources and a test file, runs every case and prints one line
each and a total (`staxtest: 214 passed, 0 failed`); `test/engine.test` runs it under `oo2-test` and fails on
`failed` not 0.

- **Pieces:** each of 7 × 4 rotations has exactly 4 cells matching the SRS shapes.
- **SRS:** every kick entry; I kicks against both walls; a T kicking into a T-slot.
- **7-bag / RNG:** each bag holds each piece once; the same seed gives the same sequence; xorshift never reaches 0.
- **Collision:** walls, floor, blocks; hidden rows are valid; pad columns 10–15 are never written.
- **Line clears:** 1–4 lines, non-adjacent rows; fill counts right after shifting.
- **Scoring:** every row of the table, the stop at 99,999,999, combos, B2B, the job multiplier from before the clear.
- **T-spin:** the 3-corner rule both ways; a T that moved last is not a T-spin.
- **Timing:** gravity at jobs 1, 7 and 10 over N frames; lock at 30; the 15-reset cap; overtime's lock delay.
- **Hold**, **game over** (block out, lock out), and a **replay**: a seed and a per-frame input log give a golden
  checksum.

### Game tests in the emulator

`test/stax.test` and its siblings, `oo2-test` scripts on the card the Makefile builds (`make test`):

- The game prints `stax: ready` when the title is up and `stax: ended, score N, effects E, refused R, tunes T` when it
  ends, so a test can wait for both.
- **Keys** with `key` and `usb` (the game reads input events, so the USB keyboard, not COM1's `type`).
- **Pixels** with `pixel X Y RGB`: points on the title plate, the panels and the well's frame against the mockups'
  PNGs; a locked cell and the falling piece's sprite at their places; `screen FILE` to save a frame for a look.
- **The menus and the files:** `test/menu.test` goes through the title's menu, the settings and their pages, and plays
  with changed keys; `test/keep.test` ends the game and starts it again to see that the settings and the high score are
  still there, with files missing, damaged and impossible to write; `STAXSET` (`test/set.test`) tries the files' forms.
- **The gamepad:** `oo2-test` has none, so `STAX-P` is the game with F1 to F12 made into gamepad 0's events, as OODOS
  makes them, and `test/pad.test` plays it from the title to LINE STOP. A real pad is a manual check.
- **The master volume** can't be tested by the card's level meter, which hears the sound before it: it is checked by ear.
- **Required:** the title shown; a game starts with its job card; hold right and the piece reaches the wall (the
  sprite's pixels at column 9); hard drop and the well's pixels; pause hides the game; Q returns to the shell;
  `STAX.UI` missing gives the error line and the prompt; and `STAX -T`, a built-in replay through the real program
  that prints the final score and the state's checksum, against golden values.

### Manual checks (the Mac app or the site's OO-2 emulator)

- [ ] It loads, finds its files and shows the title; each job's card shows its backdrop and its song starts.
- [ ] Quit returns to the shell with the console readable; Break mid-game leaves a clean console.
- [ ] No tearing or flicker: piece, ghost, redrawn rows, row shifts, job changes.
- [ ] DAS 10 / ARR 2 slides; ARR 0 jumps to the wall; a quick tap of rotate is never lost.
- [ ] A USB gamepad plays the game.
- [ ] Ghost and hard drop always agree; a piece slides along the floor for 15 resets, then locks.
- [ ] Music plays on through a pause and stops on exit; no key is lost while it plays.
- [ ] Effects play over the music, a quad's never cut off by a move's; the game runs silent without a sound card.
- [ ] High score and settings survive a restart.
- [ ] Each of the three volumes is heard to work, and the defaults are the owner's choice.
- [ ] A background job (`&` at the shell) doesn't make play stutter.

## Open questions for the owner

None open. Settled (2026-12-11): the backdrops' size in the bundle is fine; the game carries the OOCS livery's OO-2
plate in place of its own OOE mark; the job card shows the backdrop at full brightness, from a second file per job.
