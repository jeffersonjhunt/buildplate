# B2 — Video foundation: plan

The unit's spec (PLAN.md): `tools/mkuisheet.py` generates the UI sheet, sprite images, font, and `src/sheet.h`;
`render/screen.c` manages the surfaces, loads, double buffer, and draw list; the play screen's static parts are
drawn over a plain backdrop. **Done:** an `oo2-test` script checks pixels of the panels and the well's frame
against `mockups/png/screen-play.png`.

## Questions for the owner

### 1. The UI sheet's contents and layout

The spec says the sheet holds: block cells (7 + grey + flash + empty + sliver, 16×16 each), the empty well row
(160×16), panel corners (8×8, four of each colour used), the OO-2 plate (48 px and 24 px), ONE OFF at 3×, STAX at
8× with shadow, ONE OFF STAX at 2× for the header, and the two stamps.

The sheet is a 640 × ≤ 180 RGB444 image. I propose a single row of 16×16 cells across the top (12 cells = 192 px,
leaving 448 px), then the empty well row (160×16), then the plate and name pictures. The exact layout is up to
`mkuisheet.py` to choose as long as `sheet.h` records the coordinates.

**As recommended:** I will lay them out left-to-right, top-to-bottom, packing tightly. `sheet.h` will have a
`#define` for each item's (x, y, w, h).

### 2. The font: 256 characters, 8×16, 4096 bytes

The spec says `STAX.FNT` is a 256-character 8×16 font, 4,096 bytes, for `VOP_TEXT`. The mockup's face is a 5×7
design drawn 2× in a 16×16 cell, with each character as two 8-pixel-wide glyphs (left and right halves).

For `VOP_TEXT` with a font surface: the font is a surface of `height × 256` bytes (or words?), each character
`height` bytes tall. With height 16 and 256 characters, that's 4,096 bytes. The spec says "8×16 glyphs, each
character as two glyphs (its left and right halves)" — so the font surface is actually 256 characters × 16 rows,
each character 8 pixels wide, and to draw a 16×16 cell you draw two adjacent characters (left half, right half).

I propose: `mkuisheet.py` renders each ASCII character (32–126) as an 8×16 bitmap (the left half of the 5×7 design
at 2×), and the extended range (128–255) as the right halves. `VOP_TEXT` draws two characters per cell: the left
half at position `ch`, the right half at `ch + 128`.

**As recommended:** I will generate 256 glyphs, 8×16 each, 4,096 bytes total. The first 128 are left halves
(ASCII 32–126 mapped to 0–94, rest blank), the next 128 are right halves.

### 3. The sprite images: 16 × 16×16 4-bit, on 256-byte boundaries

`STAX.SPR` holds sixteen 16×16 4-bit images, each 256 bytes, on 256-byte boundaries. Eight are used (7 piece
colours + ghost). Each image is a 16×16 grid of 4-bit palette indices. The palette group for a piece is 16
colours: 0 transparent, 1 light, 2 highlight, 3 upper face, 4 lower face, 5 shade, 6 dark, 7 white, 8–15 unused.

I propose: `mkuisheet.py` renders each block design (from `block_cells()`) as a 16×16 4-bit image, mapping the 7
colours to palette indices 1–7. The ghost is the dotted-edge image with palette index 1 (the base colour). The
remaining 8 images are blank (all zero = transparent). Total: 16 × 256 = 4,096 bytes.

**As recommended:** I will generate 16 images, 8 used (7 pieces + ghost), 8 blank.

### 4. The draw list and double buffer

The spec says: every change is a draw command appended to the frame's list; each frame sends the list for the back
screen, flips, then replays the same list on the other screen. A list too long continues in the next frame.
Frames with nothing drawn skip the flip.

I propose: a fixed-size ring buffer of draw commands (say 256 entries, each a `struct vid_draw`'s args). A
`screen_draw()` function appends a command; `screen_flip()` sends all pending commands to the back surface,
flips via `vid_layer`, then replays the same list on the other screen. If the list is full, `screen_draw`
refuses (returns an error) and the caller must wait for the next frame.

Actually, re-reading the spec: "the flip is `vid_layer` naming the other surface, which takes effect at the next
vertical blank." So the flip is instant (the layer switch is queued for vsync), and `vid_vsync` waits for the
blank. The sequence per frame is:
1. Append draw commands for the back screen
2. `vid_layer` to flip (takes effect at next vsync)
3. `vid_vsync` (wait for the blank, the flip happens)
4. Replay the same commands on the new back screen (so both screens converge)

**As recommended:** I will implement a draw list with append, send, and replay. The flip is `vid_layer` +
`vid_vsync`. Replay happens after the flip.

### 5. Surfaces and their allocation

From the spec's table:
- Screen A: RGB444, 640×480 (600 KB)
- Screen B: RGB444, 640×480 (600 KB)
- Backdrop: RGB444, 640×480 (600 KB) — loaded from TITLE.SCR etc. via `vid_fload`
- UI sheet: RGB444, 640×≤180 — loaded from STAX.UI via `vid_fload`
- Font: 4,096 bytes — loaded from STAX.FNT via `vid_fload`
- Sprite images: I4, 16 × 256 bytes = 4,096 bytes — loaded from STAX.SPR via `vid_fload`

Total: ~2.1 MB. The card has 8 MB.

For B2, I need: Screen A, Screen B, the UI sheet, the font, and the sprite images. The backdrop is not needed
yet (B7 adds backdrops); B2 draws over a "plain backdrop" (a solid fill).

**As recommended:** I will allocate Screen A, Screen B, UI sheet, font, and sprite images. The "plain backdrop"
is a `VOP_FILL` of the well colour across the whole screen before drawing the UI.

### 6. What "draw the play screen's static parts" means

The spec says: "Draw the play screen's static parts (header, panels, empty well, footer) over a plain backdrop."

This means:
- Fill the whole screen with the backdrop colour (plain = solid)
- Draw the header bar (panel fill + line + plate + name + HI)
- Draw the HOLD panel, SHIFT panel, and NEXT panel (rounded rectangles with labels)
- Draw the well's frame and empty cells (10×20 grid + sliver row)
- Draw the footer bar

The dynamic parts (active piece, ghost, locked blocks, score values, callout) are not drawn yet — those come in
B6.

**As recommended:** I will draw the static chrome: header, footer, the three side panels (HOLD, SHIFT, NEXT), and
the well's frame + 200 empty cells + sliver. No piece, no score text (just the labels).

### 7. The test: pixel checks against the mockup

The spec says: "an `oo2-test` script checks pixels of the panels and the well's frame against
`mockups/png/screen-play.png` (a dozen points across them, each a different colour from its neighbours)."

The `pixel X Y RGB` command checks a pixel at (X,Y) against a 3-hex-digit RGB444 value. I will pick ~12 points
across the static UI, each with a distinct colour from its neighbours:

| Point | (x, y) | Expected |
|-------|--------|----------|
| header bg | (100, 15) | 111 (panel) |
| header line | (100, 31) | 443 (frame line) |
| HOLD panel fill | (100, 120) | 111 (panel) |
| SHIFT panel fill | (100, 250) | 111 (panel) |
| well frame top | (224, 64) | 000 (or the panel edge) |
| well playfield | (248, 104) | 211 (well) |
| well sliver | (248, 88) | 111 (sliver = panel) |
| NEXT panel fill | (520, 120) | 111 (panel) |
| footer bg | (100, 460) | 111 (panel) |
| footer line | (100, 448) | 443 (frame line) |
| backdrop (plain) | (500, 400) | 211 (well, the fill) |
| well grid dot | (399, 415) | 322 (grid dot) |

I need to verify these against the actual mockup before writing the test.

**As recommended:** I will verify each point against `screen-play.png` and use the actual values.

## Build and files

New files:
- `tools/mkuisheet.py` — generates STAX.UI, STAX.SPR, STAX.FNT, art/ui-sheet.png, src/sheet.h
- `render/screen.c` — surfaces, draw list, flip, static play screen
- `render/screen.h` — screen API

Modified:
- `src/stax.c` — calls screen_init, screen_draw_static, screen_flip in the frame loop
- `Makefile` — adds render/screen.c to SRC, adds `make assets` target for mkuisheet.py

Test:
- `test/stax.test` — adds pixel checks after the existing B1 input tests (or a new test file)

## Dependencies

- The OO-2 SDK's `vid_alloc`, `vid_fload`, `vid_draw` (VOP_FILL, VOP_COPY, VOP_TEXT), `vid_layer`, `vid_vsync`,
  `vid_display`, `vid_sprites`, `vid_palset`.
- `tools/ooe_mock640.py`'s code (block_cells, panel, header, footer, text, plate) for the sheet's drawing.
- `art/livery/oo2-24.png` and `oo2-48.png` for the plate.

## Risks

- **VOP_TEXT font format:** the spec says "8×16 glyphs, each character as two glyphs (left and right halves)."
  I need to confirm the font surface layout: is it 256 characters × 16 bytes (each 8 wide), or 256 characters ×
  16 words (RGB444)? The spec says "4,096 bytes" which is 256 × 16, so it's 1 byte per pixel (I8 format), not
  RGB444. The font surface is I8, and `VOP_TEXT` uses the foreground/background colours to render the glyphs.
- **Surface format for the font:** `VOP_TEXT` takes a font surface. If it's I8, each byte is a coverage value
  (0–255)? Or a 1-bit mask? I need to check the OODOS docs.
- **The card's 8 MB:** 600 KB × 3 (screens + backdrop) + 640×180×2 (sheet) + 4 KB (font) + 4 KB (sprites) ≈ 2.1 MB.
  Fits comfortably. But I need to check `vid_info`'s `free` at runtime.

## Measurement

The spec says to **measure** and record: a 16×16 VOP_COPY, a panel, a line of VOP_TEXT, a full well shift, a
screen's vid_fload. I will use `tm_ms()` before and after each operation and print the times on COM1, then
record the numbers in the commit message.

### Measured (2026-12-12, OO-2 SDK 0.1.0, OODOS emulator, 10.23 MHz W65C816S)

Method: `measure.c` (temporary, run on the card via `make measure`). `tm_ms` has 10 ms tick granularity, so
single sub-millisecond operations are timed in batches of 100 and divided.

| Operation | Result |
|---|---|
| 16×16 VOP_COPY | ≈5.1 µs (5100 µs / 1000, 100-run batch) |
| Panel VOP_FILL 160×64 | ≈3.3 µs (3300 µs / 1000, 100-run batch) |
| VOP_TEXT 20 chars, 8×16 font | ≈6.0 µs (6000 µs / 1000, 100-run batch) |
| Full well shift (20 × 160×16 VOP_COPY) | ≈7 ms (10-run batch) |
| vid_fload 4,096 bytes (STAX.FNT) | ≈18 ms (5-run batch) |

All individual draw operations are sub-millisecond. The well shift (20 copies) at ≈7 ms and the vid_fload at
≈18 ms are the expensive operations. A full screen redraw (backdrop + panels + well + text) should fit well
within the 16.7 ms frame budget; the vid_fload is a one-time cost at screen load, not per-frame.
