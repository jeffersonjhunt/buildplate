# B3 — Engine core: plan

The unit's spec (PLAN.md): pieces, board, fill counts, RNG and the 7-bag, collision, in plain C. `STAXTEST`, the
engine test program, and `test/engine.test`. **Done:** the engine tests for pieces, bag/RNG and collision pass.

## What B3 builds

The engine is plain C with no OODOS calls. B3 adds the static data and the core queries that B4–B5 build on:

- **`engine/pieces.c`** — the 7 tetromino shape tables: 7 pieces × 4 rotations × 4 (dx, dy) cell offsets. The
  standard SRS shapes in their spawn orientations. 224 bytes of signed bytes.
- **`engine/rng.c`** — 16-bit xorshift PRNG (state never 0) and the 7-bag: Fisher–Yates shuffle with rejection
  sampling from PRNG bytes, deal in order, refill when empty. The `queue[6]` preview.
- **`engine/board.c`** — the 640-byte board (40 rows × 16-byte stride, `index = y × 16 + x`, 0 empty, 1–7 piece
  type), the 40-byte row fill counts, `board_collides(type, rot, x, y)` for wall/floor/block collision, and
  `board_place(type, rot, x, y)` to write a piece's cells and update the fill counts. Pad columns 10–15 are never
  written.
- **`stax.h`** — the constants (board dimensions, piece types, rotation states, piece indices 1–7).
- **`engine/engine.h`** — the engine's API: the types, the shape table accessors, the RNG and bag functions, the
  board functions. The existing `engine.h` (frame/input/DAS/ARR) is kept as-is; B3's additions go into a new header
  or are added to the existing one.
- **`test/staxtest.c`** — the engine test program: a `main` that runs every case and prints one line each plus a
  total (`staxtest: N passed, 0 failed`). Built by a second Makefile target.
- **`test/engine.test`** — the `oo2-test` script that runs `STAXTEST` on the card and fails on `failed` not 0.

## Files

New:
- `stax.h` — board dimensions, piece type enum (1–7), rotation enum (0–3), constants
- `engine/pieces.c` + the shape table (could be a separate `engine/pieces.h` or in `stax.h`)
- `engine/rng.c` — xorshift16 + 7-bag
- `engine/board.c` — board alloc, collision, place, fill counts
- `test/staxtest.c` — the engine test program
- `test/engine.test` — the oo2-test script

Modified:
- `Makefile` — add the engine sources, the `staxtest` target, the `engine-test` target
- `engine.h` — add B3's types and function declarations (or a new `engine/core.h`)

## The shape tables

Standard SRS. Each piece has 4 rotation states (0, R, 2, L), each with 4 cell (dx, dy) offsets. The box origin is
the top-left of the bounding box (4×4 for I and O, 3×3 for J, L, S, T, Z).

Piece indices: 1=I, 2=O, 3=T, 4=S, 5=Z, 6=J, 7=L (matching the spec's board values).

Spawn orientations (from the spec's table):
- I: flat, horizontal (rotation 0)
- O: 2×2 (rotation 0, all rotations are the same)
- T: flat side down, point up (rotation 0)
- S, Z: flat (rotation 0)
- J: flat, nub top-left (rotation 0)
- L: flat, nub top-right (rotation 0)

The shapes are encoded as `struct cell { int8_t dx, dy; }` arrays: `SHAPES[7][4][4]` (piece, rotation, cell).

## The RNG and 7-bag

```
uint16_t xorshift16(uint16_t *state)  // returns a new value, never 0
void bag_init(uint16_t *rng, uint8_t *bag)  // Fisher-Yates with rejection sampling
uint8_t bag_next(uint16_t *rng, uint8_t *bag, int *bag_left)  // deal one, refill if empty
```

Rejection sampling: to pick a random index in [0, n), generate 16-bit values and reject those ≥ 65536 - (65536 % n).
For n=7: reject values ≥ 65536 - (65536%7) = 65536 - 1 = 65535, i.e. reject only 65535. Actually 65536/7 = 9362
remainder 2, so the bound is 9362*7 = 65534. Reject values ≥ 65534.

## The board

```
#define BOARD_W 10
#define BOARD_H 40
#define BOARD_STRIDE 16
#define BOARD_SIZE (BOARD_H * BOARD_STRIDE)  // 640

uint8_t board[BOARD_SIZE];  // 0 empty, 1-7 piece type
uint8_t row_fill[BOARD_H];  // cells filled per row, full at 10
```

- `board_clear()`: zero the board and fill counts.
- `board_collides(type, rot, x, y)`: for each of the 4 cells, check (a) x in [0,10), (b) y in [0,40), (c) the cell
  is empty. Returns 1 if any cell is out of bounds or occupied.
- `board_place(type, rot, x, y)`: write the 4 cells, increment the fill counts.
- `board_cell(x, y)`: return the cell's value (0 or piece type). For x ≥ 10 or y ≥ 40, return 1 (occupied).

## STAXTEST

A plain C program with a `main()` that:
1. Tests each of 7 × 4 rotations has exactly 4 cells matching the SRS shapes.
2. Tests the 7-bag: each bag holds each piece once (7 deals per bag).
3. Tests the same seed gives the same sequence.
4. Tests xorshift never reaches 0 (run 65535 iterations, check state ≠ 0).
5. Tests collision: walls (left, right, floor), blocks (place a piece, check collision), hidden rows (y ≥ 20 is
   valid), pad columns (x ≥ 10 is out of bounds).
6. Prints one line per test: `PASS: description` or `FAIL: description`.
7. Prints the total: `staxtest: N passed, M failed`.

The Makefile builds `STAXTEST` from the engine sources + `test/staxtest.c`, no OODOS. It runs natively (not in the
emulator) for development, and `test/engine.test` runs it under `oo2-test` for the card build.

Wait — the spec says `test/engine.test` runs it under `oo2-test`. That means `STAXTEST` is built as an OODOS
program (with `cl65 -t oodos`) and run on the card. The engine is plain C (no OODOS calls), but the test program
itself is an OODOS program that prints to the console.

Actually, re-reading: "a second program built from the engine's sources and a test file, runs every case and prints
one line each and a total". The test file has a `main()`. It can be built two ways:
1. Natively (for development): `gcc -o staxtest test/staxtest.c engine/*.c`
2. For the card: `cl65 -t oodos -o STAXTEST test/staxtest.c engine/*.c os.lib`

The `oo2-test` script runs the card build. For development, a native build is faster. The Makefile should support
both.

## Questions for the owner

### 1. Where do the shape tables live?

The spec says `engine/pieces.c` for shape tables. I propose: the tables are in `engine/pieces.c` as a `const`
array, exposed via a function `const struct cell *piece_cells(int type, int rot)`. The `struct cell` is in
`stax.h`.

**As recommended:** tables in `pieces.c`, accessor in the header.

### 2. Does B3 include `game_init` and `game_step`?

The spec's Engine API lists `game_init(job, seed)` and `game_step(held, pressed)`. But `game_step` includes input
handling, gravity, lock delay, line clears, scoring — all of B4 and B5. B3 is just the building blocks: pieces,
board, RNG, collision.

I propose: B3 does NOT implement `game_init` or `game_step`. Those come in B4 (movement adds gravity, lock delay)
and B5 (rules adds line clears, scoring). B3 provides the pieces, board, RNG/bag, and collision that B4–B5 call.

**As recommended:** B3 is the data and queries only; `game_init`/`game_step` are B4+.

### 3. STAXTEST: native or card-only?

The spec says `test/engine.test` runs `STAXTEST` under `oo2-test`. I propose both: a native build for fast
iteration during development, and the card build for the `oo2-test` script. The Makefile gets a `staxtest` target
(native) and the card build includes `STAXTEST`.

Actually, the engine is plain C — it should compile natively with gcc. The card build uses cl65. The test program
uses `printf` which works in both (OODOS's console and native stdout).

**As recommended:** both native and card builds. The Makefile's `test` target runs the native build; `engine.test`
runs the card build under `oo2-test`.

### 4. The existing `engine.h` and `engine.c`

The current `engine.h` has the frame/input/DAS/ARR state from B1. B3 adds the piece/board/RNG types and
functions. I propose: add B3's declarations to the existing `engine.h` (it's the engine's header), and the new
source files are `engine/pieces.c`, `engine/rng.c`, `engine/board.c`. The existing `engine.c` (frame tick, DAS/ARR)
stays as-is.

**As recommended:** extend `engine.h`, add the three new source files.

## Risks

- **SRS shape tables:** getting the cell offsets right for all 28 shapes (7 × 4) is error-prone. Mitigate by
  testing each shape's 4 cells against a known-correct reference (the SRS spec's diagrams).
- **Rejection sampling:** the bound calculation must be correct or the bag will be biased. Test by counting
  occurrences over many bags.
- **Board stride:** 16-byte stride (10 used + 6 pad) is unusual. Test that pad columns are never written.

## Owner's answers (2026-12-12)

1. Shape tables in `pieces.c`, accessor in the header. **As recommended.**
2. B3 is data and queries only; `game_init`/`game_step` are B4+. **As recommended.**
3. Both native and card builds of STAXTEST. **As recommended.**
4. Extend existing `engine.h`, add `engine/pieces.c`, `engine/rng.c`, `engine/board.c`. **As recommended.**
