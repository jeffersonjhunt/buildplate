# B5 — Rules: plan

## Scope

Line clears, scoring (T-spin, combo, B2B, job multiplier), jobs every 10 lines,
overtime with shrinking lock delay, block out and lock out game over, and the
replay test with a golden checksum.

## Files

### engine/board.c (modify)

- `board_clear_lines(int *rows, int count)`: remove the given full rows,
  shift rows above downward, update `row_fill`. Returns the number of rows
  actually cleared. The `rows` array is sorted ascending (bottom to top).
- `board_is_empty(void)`: 1 if every row's fill count is 0.

### engine/game.c (modify)

- **T-spin detection:** add `last_was_rot` and `last_kick` to `struct game`.
  Set `last_was_rot=1` on a successful T rotation, clear it on shift.
  `tspin_detect(g)`: if `last_was_rot` and piece is T, check the 4 diagonal
  corners of the 3×3 box. 3 or more occupied (wall/floor count) → T-spin.
  The "active" corner (the one the T points into) determines full vs mini;
  mini T-spins are out of scope for v1 (spec says so), so any 3 corners =
  full T-spin.

- **Line clear + scoring in `game_lock`:**
  1. `board_place` (already there).
  2. Detect T-spin before clearing (corners of the locked T).
  3. Find full rows (scan `row_fill`), collect their y indices.
  4. `board_clear_lines` — remove and shift.
  5. Score: base × job (job before the clear, capped at 99 for the
     multiplier). T-spin overrides the base. B2B: if this clear is a "difficult"
     clear (quad or T-spin with ≥1 line) and the previous clear was also
     difficult, multiply by 1.5 (use the B2B table: 1200, 1200, 1800, 2400).
  6. Combo: if lines cleared > 0, combo++; else combo = -1. Add 50 × combo ×
     job (combo starts at 0 on first consecutive clear, so first clear adds 0).
  7. Lines += count. Check for job advance: if lines crossed a multiple of
     `LINES_PER_JOB`, job++ (overtime: job keeps counting past 10).
  8. Overtime lock delay: every 10 lines past job 10, lock delay shrinks by
     2 frames, floor 12. Store as `lock_frames` in the game state.
  9. Lock out: after `board_place`, if all 4 cells are at y ≥ 20, game over.
  10. Block out: already handled (spawn collision check).

- **Scoring table** (multiplier = job, capped at 99):
  | Clear | Base |
  |---|---|
  | Single | 100 |
  | Double | 300 |
  | Triple | 500 |
  | Quad | 800 |
  | T-spin (0 lines) | 400 |
  | T-spin single | 800 |
  | T-spin double | 1200 |
  | T-spin triple | 1600 |
  | B2B quad | 1200 |
  | B2B T-spin single | 1200 |
  | B2B T-spin double | 1800 |
  | B2B T-spin triple | 2400 |

- **New event bits:** `EV_CLEAR` (line count in `g->clear_count`),
  `EV_TSPIN`, `EV_B2B`, `EV_COMBO`, `EV_NEWJOB`, `EV_GAMEOVER`.

### engine/score.c (new)

Extract scoring into its own file for clarity:
- `score_clear(struct game *g, int lines, int tspin, int b2b)`: compute and
  add the points. Returns the callout string index for the renderer.
- `score_table[8][10]`: base points indexed by [clear_type][job-1], precomputed
  by a generator (or just `base * job` at runtime — 8×10 = 80 entries, trivial).
  Actually: just compute `base * job_mult` at runtime. The B2B values come from
  a separate 4-entry table.

Actually, to keep it simple and avoid a separate file: put the scoring logic in
`game.c` as a static function. The spec's repo layout shows `engine/score.c`
but that's a suggestion, not a requirement. One file is fine.

### src/engine.h (modify)

- Add to `struct game`: `last_was_rot`, `last_kick`, `combo` (signed, -1 =
  none), `b2b` (0/1), `lock_frames` (current lock delay, starts at 30),
  `clear_count` (lines cleared this lock), `callout` (event index for
  renderer).
- Add `LINES_PER_JOB` define (10).
- Add scoring prototypes if in a separate file (probably not needed).

### stax.h (modify)

- `LINES_PER_JOB 10u`

### test/staxtest.c (modify)

New tests (target ~40+ new, ~140 total):

**Line clears:**
- Single line clear: fill row 0 except one cell, place a piece to complete
  it. Check score = 100 × job, lines = 1.
- Double: fill two rows. Score = 300 × job.
- Triple: 500 × job.
- Quad: 800 × job.
- Non-adjacent rows (e.g. rows 0 and 5): both clear, rows above shift.
- Fill counts correct after shift.
- Board empty after clear (rows above shifted down).

**Scoring:**
- Job multiplier: same clear at job 1 vs job 5.
- B2B: quad followed by quad → second gets 1200. Quad followed by single →
  single breaks B2B. T-spin single after quad → 1200.
- Combo: two consecutive clears → combo 1 on second (50 × 1 × job). Clear
  followed by no-clear → combo resets to -1.
- Score saturation: fill score near 99M, make a clear, check it caps.
- Drop points don't count for B2B or combo.

**T-spin:**
- T rotated into a slot where 3 corners are filled → T-spin detected.
- T shifted (not rotated) into same position → not a T-spin.
- T rotated but only 2 corners filled → not a T-spin.
- T-spin with 0 lines: 400 × job.
- T-spin single: 800 × job.
- Corner at wall counts as occupied.

**Jobs:**
- 10 lines → job advances from 1 to 2.
- Overtime: job 10 → 11 after 10 more lines.
- Overtime lock delay: at job 11, lock_frames = 28. At job 21, lock_frames =
  12 (floor).

**Game over:**
- Block out: fill the spawn area, spawn → state = over.
- Lock out: place a piece entirely at y ≥ 20 → state = over.

**Replay:**
- Fixed seed, fixed input script (sequence of frames with held/pressed
  masks). Run the game for N frames. Checksum the final state (score, lines,
  job, board). Compare against a golden value.

## Replay test design

The replay test runs a deterministic sequence:
1. `game_init(&g, 1, 0xABCD)` — fixed seed.
2. A hardcoded array of (held, pressed) pairs, ~200 frames.
3. After each `game_step`, accumulate a running checksum (e.g. FNV-1a of
   score + lines + job + a board hash).
4. At the end, compare the final checksum against a golden constant.

The input script should exercise: shifts, rotates, soft drop, hard drop, hold,
line clears, T-spins. The golden value is generated by running the test once
and recording the output.

## Questions for the owner

None — the spec is unambiguous on all B5 rules. The scoring table, T-spin
detection, combo/B2B logic, job progression, overtime lock delay, and game
over conditions are all specified.

## Risks

- **T-spin corner detection** needs to know the T's center cell. The 3×3 box
  center is at (px+1, py+1). The 4 diagonals are (px, py), (px+2, py),
  (px, py+2), (px+2, py+2) in board coords. Walls (x<0, x>9, y<0) count as
  occupied.
- **Non-adjacent line clears:** must shift rows correctly. Clearing row 0 and
  row 5 means rows 1-4 shift down by 1 (above row 0), rows 6+ shift down by 2
  (above both). The algorithm: for each row from bottom to top, if it was
  cleared, shift all rows above it down by 1.
- **cc65 uint32_t arithmetic:** score × job can overflow uint32_t if score is
  near 99M and job is 99: 99M × 99 = 9.8B > 4.29B. Must check before
  multiplying: if score > (SCORE_MAX - pts) / job_mult, cap.

## Verification

- All existing B3+B4 tests still pass (97).
- New tests: ~40+.
- Negative test: break the T-spin corner count (change 3 to 2), see the T-spin
  test fail. Break B2B (remove the ×1.5), see the B2B test fail.
- Clean build, cc65, emulator.
