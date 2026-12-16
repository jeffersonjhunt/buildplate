# B6 — Play screen

The full play screen: the falling piece and its ghost as full-resolution sprites, locked cells, the HUD,
HOLD and NEXT, the callout, the line-clear flash and the well's row shift, pause, game over's grey and the
LINE STOP box, and `STAX -T`. The double buffer and the draw list go from stub to working, so the screen is
drawn to the back buffer, flipped by `vid_layer`, and the frame's list replayed on the other buffer.

Spec: spec.md "Video", "Blocks and sprites", "Screen layout", "Drawing rules", "Main loop", "Required".
PLAN.md: "B6 — Play screen".

## What changes and where

| File | What |
|---|---|
| `render/screen.h` | `struct screen` gains the draw-list buffer and a dirty flag. |
| `render/screen.c` | True double buffer: `screen_draw` records to the list and targets the back buffer; `screen_flip` sends the list, flips by `vid_layer`, replays on the new back. `screen_play_frame` replaces `screen_play_static` as the per-frame play draw. Sprites: `vid_palset`, `vid_sprites`. |
| `render/draw.c` (new) | The play-screen drawing: locked cells, HUD, HOLD, NEXT, the callout, the flash, the row shift, pause, game over. Kept separate from `screen.c` (surfaces, the list, the flip) so each has one job. |
| `render/draw.h` (new) | Its prototypes. |
| `engine/game.c` | A `game_ghost_y(g)` helper (where the piece lands) for the ghost sprite; the event bits already exist. |
| `src/stax.c` | The state machine (title → jobcard → countdown → playing ⇄ paused → over) and the main loop per the spec's order. Wires `struct game` instead of the B1 `struct engine`. The `-T` replay. The `stax: ended, score N, ...` line. |
| `src/sheet.h` | Unchanged (already has every cell, the well row, the plate, the name). |

`src/sheet.h`, `tools/mkuisheet.py`, the engine (pieces, rng, board, srs) are untouched except for
`game_ghost_y`. The sprite images, the font and the sheet are already generated and correct.

## The double buffer and the draw list

Two 640×480 RGB444 surfaces, `scr_a` and `scr_b`. `front` (0 or 1) names the one the layer shows; the other
is the back. `struct screen` gains:

```c
struct screen {
    unsigned scr_a, scr_b;
    unsigned sheet, font, sprimg;
    unsigned front;
    struct {                     /* the frame's draw list, replayed on the other screen */
        unsigned op;
        unsigned arglen;
        unsigned char args[32];
    } list[LIST_MAX];
    unsigned list_len;
};
```

`LIST_MAX` is sized from the memory budget (the spec caps the list at 2 KB; a command's args fit 32 bytes).
`screen_draw(s, op, args, arglen)` appends to the list and also sends the command **to the back surface**
right away (the command names the surface at its arg byte 0 for FILL/TEXT, byte 6 for COPY; `screen_draw`
rewrites that byte to the back before `vid_draw`). `screen_flip(s)`:

1. If `list_len` is 0: `vid_vsync()` and return — nothing drawn, skip the flip (the spec's rule).
2. `vid_layer` naming the back surface (takes effect at the next vertical blank).
3. `vid_vsync()` — wait for the blank so the flip and the sprite write land together.
4. Write the sprite entries (`vid_sprites`), see below.
5. Replay the frame's list: for each command, rewrite its destination to the **new** back (the one just
   uncovered) and `vid_draw` it, so both buffers converge.
6. Toggle `front`; `list_len = 0`.

The emulator note in B2's `screen_flip` ("the emulator's `vid_layer` MAP change does not take effect
reliably") must be re-checked: B6's tests read pixels through `vid_vsync`, so the flip has to actually swap
the surface. If the emulator still does not, that is a failure to report to the owner, not a pass.

## Sprites

The active piece is sprites 0–3 (one 16×16 4-bit image per occupied cell); the ghost is sprites 4–7 (the
dotted-edge image, same palette group). Positions are screen pixels: a cell at well column `c`, visible row
`r` is at (240 + 16c, 96 + 16r); a cell of the hidden row just above the playfield is at y 80.

The sprite image surface is 4096 bytes: 16 images on 256-byte boundaries. Image `i` is at 256-byte unit `i`.
So the active piece of type `t` (1–7) uses image `t-1`; the ghost uses image 7.

The 8-byte entry (the Programmer's Guide ch. 8 "Sprites", little-endian):

| byte | field |
|---|---|
| 0–1 | bits 14–0 the image offset in 256-byte units (0 for 4-bit); bit 15 the 8-bit flag (0, 4-bit) |
| 2–3 | X, 10 bits; byte 3 bit 7 = FULL (set, since `VDF_FULL` is on) |
| 4–5 | Y, 10 bits |
| 6 | bits 0–1 flips (0); bits 2–3 depth (3, in front); bits 4–7 collision groups (0) |
| 7 | bits 0–3 the palette offset; bits 4–5 width (2 for 16); bits 6–7 height (2 for 16) |

`vid_display` is set once at init (sprites on, `VDF_FULL`, the image surface). Each frame, `vid_sprites`
writes entries 0–7. A cell with no block, or a hidden sprite (paused, game over, no piece), is hidden with
depth 0.

**`vid_display` names only the fields in `which`:** to name the image surface the call must set
`vd.which = VDW_SPRITES | VDW_SPRIMG` (and `vd.sprimg`); omitting `VDW_SPRIMG` leaves the image surface
un-named and the card draws no sprite (the call still returns 0). Verified in the emulator: with
`VDW_SPRIMG` a full-resolution 16×16 sprite renders; without it, the raster's `sprites_ok()` is false and
nothing draws.

**Flip + vsync timing (de-risked 2026-12-13):** a single `vid_vsync` after a `vid_fill` does not guarantee
the fill is on screen — the raster may not have reached the bottom when the frame is read. Wait a few
`vid_vsync` before sampling a pixel in a test, and the main loop's `vid_vsync` is the frame boundary. The
`vid_layer` MAP flip (back → front) does take effect in the emulator (screen A red → B green confirmed).

The palette: `vid_palset` fills the program's palette, 256 entries of `$0RGB`. Entry 0 transparent. For each
piece `t` (1–7) the 16-colour group the sprite references is laid out at a fixed palette offset, so the
sprite's byte-7 palette offset selects the piece's colours. The seven groups are built in `screen_init` from
the same `sprite_palette` values `tools/mkuisheet.py` uses (light, highlight, upper face, lower face, shade,
dark, white). The ghost image's index 1 (its dotted edge) reads from the same group, so it is the piece's
colour.

## The frame

`game_ghost_y(g)`: from the piece's position, drop it until `board_collides` at the next row; return the
lowest `py` that does not collide. The ghost sprite uses that `py`; the active sprite uses `g->py`. Both are
recomputed every frame (cheap: at most `BOARD_H` collision checks).

`render/draw.c`'s `screen_play_frame(s, g)` draws, into the back buffer via `screen_draw`:

- **Locked cells:** for each of the board's 20 visible rows and 10 columns, a filled cell is one `VOP_COPY`
  of its piece's 16×16 from the sheet (`CELL_<piece>`), an empty cell a `VOP_COPY` of `CELL_EMPTY`. Only the
  cells that changed since the last frame are copied (the draw list is small); on a full well that is 200
  copies, which is why the row shift below matters. The well's static frame, sliver and grid dots are drawn
  once at the start of a game (the screen is cleared and the well is static), not every frame.
- **HUD:** OUTPUT (score, 8 digits), JOB (2 digits), LAYERS (3 digits). Redrawn only when `events` says they
  changed (`EV_LOCK`/`EV_CLEAR` for score and lines, `EV_NEWJOB` for job). The header's HI score is static for
  B6 (it is set from the high score file in B10).
- **HOLD:** the held piece centred in (32,80)–(207,159), four `VOP_COPY` of its cells; blank when `hold_type`
  is 0 or `hold_used` (dimmed per the spec in B10; B6 draws it greyed or absent — absent for now).
- **NEXT:** the five queued pieces in 64×32 slots from y 96, 48 apart; each piece's cells `VOP_COPY` from the
  sheet, centred in its slot.
- **Callout:** when `events` has a clear, T-spin, B2B or combo, draw the action text ("SINGLE", "DOUBLE",
  "TRIPLE", "QUAD", "T-SPIN", "T-SPIN DOUBLE", "QUAD B2B", "COMBO n") in (32,384)–(207,431) for 60 frames. The
  text is a `VOP_TEXT` (see the font below).
- **Line-clear flash:** on `EV_CLEAR`, the cleared rows are filled `$FFF` (a `VOP_FILL` or a `VOP_COPY` of
  `CELL_FLASH` per cell) for 6 frames, then the well's rows above fall by the shift. The flash is drawn by the
  screen, not the engine: the engine already moved the rows in `board_clear_lines`; the screen holds the six
  flash frames over the rows that were full, then does the visual shift. Because the engine and the screen
  agree on the rows, the screen keeps the cleared row numbers and the count from the lock.
- **Row shift:** after the flash, one `VOP_COPY` of the well above the cleared rows down by 16×n px (the card
  handles the overlap), then the empty-row strip (`WELL_ROW`) from the sheet into the top n rows. This is the
  one big copy the spec calls out.
- **Pause:** on `EV` (state → paused) the well is filled with empty rows (the `WELL_ROW` strip, 20×), HOLD and
  NEXT are cleared, and sprites 0–7 are hidden. On resume, after the countdown, all are redrawn.
- **Game over:** on `EV_GAMEOVER` the stack turns grey a row every 2 frames from the bottom (`CELL_GREY`
  `VOP_COPY` per cell, 10 per row), then the LINE STOP box (212,148)–(427,340) with OUTPUT, JOB, LAYERS and
  NEW HI SHIFT (the high-score check is B10; B6 draws the box and the values).

## The font

`STAX.FNT` is 256 glyphs × 16 bytes: a 5×7 face drawn 2× in a 16×16 cell, with the left halves at codes
32–126 and the right halves at 160–254. `VOP_TEXT` takes one character at a time and its font is 8 pixels
wide per character, so a 16-pixel-wide glyph needs **two** `VOP_TEXT` commands: the left half at `x`, the
right half at `x+8`, each 8 pixels wide. `render/screen.c`'s `text()` (currently one half per character,
which is why the static screen's text is half-width) is fixed to emit both halves. The callout and the HUD
both use it. A character at font position `ch` (a C char, 32–126) is drawn as glyph `ch` (left) and glyph
`ch + 128` (right).

## The main loop and the state machine

`src/stax.c` holds `struct screen scr` and `struct game g` (the B3+ game, not the B1 engine). The states:

- `title`: a plain backdrop (B6 has no `TITLE.SCR` yet; that is B7) with the title plate from the sheet.
  START JOB begins a job 1 game; QUIT exits. For B6 the title is minimal — enough to start a game and quit,
  since the job card and the title screen's art are B7.
- `jobcard`: the job's band (the job number and speed) over the backdrop, 120 frames, any key skips. B6
  draws a plain band; the backdrop and the song title are B7.
- `countdown`: 3-2-1 over the well, 60 frames each, also after resume.
- `playing`: the full frame above. `game_step(g, held, pressed)` per frame.
- `paused`: the pause frame; RESUME goes to the countdown, RESTART to the title, QUIT exits.
- `over`: the grey + LINE STOP box; R restarts (to the title), Q quits.

The loop, in the spec's order:

```
apply the frame's draw list to the back screen      (screen_draw already sent it; this is the list replayed)
if anything was drawn: vid_layer -> the back        (screen_flip does the flip)
vid_vsync()                                          (screen_flip waits here)
vid_sprites(entries 0-7)                             (screen_flip writes them, after the flip)
input_poll(&g.eng)
elapsed = tm_ms() - last_vsync; last_vsync = tm_ms()
engine_tick(&g.eng, elapsed)
g.events = 0
game_step(&g, g.eng.held, pressed)
screen_play_frame(&scr, &g)                          (records this frame's list)
if tm_ms() says frames were missed: game_step again, up to 3, with the same input
```

The catch-up: after the first `game_step`, if `tm_ms()` advanced more than a frame, run `game_step` again
with the same `held`/`pressed`, up to 3 times, so the speed stays tied to real time. The draw list is
rebuilt for the last state each frame (the screen reads the current board and piece, not a delta), so the
catch-up does not need extra drawing.

`-T` (the built-in replay): with the `-T` command line, instead of reading input the loop plays a fixed
script (a sequence of actions over a fixed number of frames, a fixed `rng_seed` from `game_init`). At the
end it prints the final score and the board's checksum (a sum of the board's cells) as `stax: -T score N
sum S`. The golden values are recorded from the first correct run and committed as the expected line; a
change to the engine or the render that moves them is a test failure.

## The exit line

`stax: ended, score N` (the spec's form). B6 prints the score; `effects E, refused R, tunes T` are 0 until
B9 and B8 (no sound yet). The `stax: ready` line stays.

## Measure

- **The worst frame:** a frame with a hard drop, a four-line clear and a spawn. Measured in the emulator
  (the frame's CPU time from `tm_ms`, or the emulator's cycle count if it exposes one), reported in the
  commit message.
- **The row shift at job 10:** the frame count (and CPU time) of the well's row shift for a four-line clear
  at job 10's speed. Reported, not pinned.

 ## Tests

 Host (`test/staxtest.c`): `game_ghost_y` — a piece over a flat floor, over a stack, and against a wall (the
ghost lands where the hard drop would). The board's `board_clear_lines` is already tested in B5.

 Emulator (`test/stax.test`, the spec's "Required"):

 **Timing.** `oo2-test`'s `sleep N` is **N milliseconds of machine time**, and `pixel`/`screen` read the card's
 **last finished frame** — a layer or surface change is visible only from the frame after the **next** vertical
 blank (~34 ms). After any screen change, `sleep 100` (or at least ~34 ms) before a `pixel` or `screen` step;
 a shorter sleep reads the previous frame (e.g. the console's text), and the check fails for want of timing,
 not of pixels.

 - `stax: ready` when the title is up; `stax: ended, score N` at the end.
- A game starts (job card, countdown, playing).
- Hold right: the piece reaches the wall; the sprite's pixels are at column 9 (`pixel 399 104 ...` for a cell
  at well column 9, row 0).
- Hard drop: the well's pixels show the locked cells (`pixel` at the dropped piece's cells).
- Pause: the well is blanked (`pixel` the well's playfield = the empty cell's colour).
- Q from the pause or game-over returns to `SYSTEM:/>`.
- `STAX -T`: the built-in replay prints its golden `score N sum S`.
- A locked cell and the falling piece's sprite at their places (two `pixel` checks: one on a locked cell in
  the well, one on the active sprite's pixels).

The negative test (the SDLC requires one): a deliberate fault (a wrong sprite palette offset, or a
ghost-off-by-one row) must be caught by one of the pixel or the `-T` checks.

 ## Open questions for the owner

 - **The emulator's `vid_layer` flip.** B2 deferred the flip because the emulator's MAP change "does not take
   effect reliably." If B6's `vid_layer` flip still does not swap the surface in the emulator, the pixel tests
   will read the wrong buffer. That is a failure to report, per the project rules; it may need an emulator
   note or an OODOS request, not a workaround in the game.
- **`LIST_MAX`.** The memory budget caps the draw list at 2 KB. If a full well (200 cell copies) plus the
  HUD and the row shift exceed it in one frame, the list carries over to the next frame in order (the spec
  allows a too-long list to continue). Confirm the budget is enough for the worst frame, or the list wraps.
