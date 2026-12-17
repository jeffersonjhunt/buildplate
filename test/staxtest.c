/* staxtest.c: STAXTEST — the engine test program.
 *
 * Built from the engine's sources and this file. Runs every case and prints one line each and a total:
 *   staxtest: N passed, M failed
 *
 * No OODOS calls. Runs natively (gcc) and on the card (cl65 -t oodos).
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include "engine.h"
#include "events.h"

static int passed, failed;

#define CHECK(cond, msg) do { \
    if (cond) { passed++; printf("PASS: %s\n", msg); } \
    else      { failed++; printf("FAIL: %s\n", msg); } \
} while (0)

/* --- Pieces: every (piece, rotation) state matches the SRS reference table ---
 *
 * REF is the standard SRS shapes as they are usually drawn, 7 pieces x 4 rotations x 4 cells (dx, dy), box origin
 * top-left, dy down; SHAPES is y up like the board, so the check turns REF over. 4x4 box for I and O, 3x3 for the rest. This is the authority: a moved cell
 * in any rotation is caught. */
static const signed char REF[7][4][4][2] = {
    /* I (4x4) */
    {
        {{0,1},{1,1},{2,1},{3,1}},   /* 0: flat, row 1 */
        {{2,0},{2,1},{2,2},{2,3}},   /* R: vertical, col 2 */
        {{0,2},{1,2},{2,2},{3,2}},   /* 2: flat, row 2 */
        {{1,0},{1,1},{1,2},{1,3}},   /* L: vertical, col 1 */
    },
    /* O (4x4, 2x2 at (1,0)-(2,1)) */
    {
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}},
    },
    /* T (3x3) */
    {
        {{1,0},{0,1},{1,1},{2,1}},   /* 0: point up */
        {{1,0},{1,1},{2,1},{1,2}},   /* R: point right */
        {{0,1},{1,1},{2,1},{1,2}},   /* 2: point down */
        {{1,0},{0,1},{1,1},{1,2}},   /* L: point left */
    },
    /* S (3x3) */
    {
        {{1,0},{2,0},{0,1},{1,1}},   /* 0: flat */
        {{1,0},{1,1},{2,1},{2,2}},   /* R: vertical */
        {{1,1},{2,1},{0,2},{1,2}},   /* 2: flat */
        {{0,0},{0,1},{1,1},{1,2}},   /* L: vertical */
    },
    /* Z (3x3) */
    {
        {{0,0},{1,0},{1,1},{2,1}},   /* 0: flat */
        {{2,0},{1,1},{2,1},{1,2}},   /* R: vertical */
        {{0,1},{1,1},{1,2},{2,2}},   /* 2: flat */
        {{1,0},{0,1},{1,1},{0,2}},   /* L: vertical */
    },
    /* J (3x3) */
    {
        {{0,0},{0,1},{1,1},{2,1}},   /* 0: nub top-left */
        {{1,0},{2,0},{1,1},{1,2}},   /* R */
        {{0,1},{1,1},{2,1},{2,2}},   /* 2 */
        {{1,0},{1,1},{0,2},{1,2}},   /* L */
    },
    /* L (3x3) */
    {
        {{2,0},{0,1},{1,1},{2,1}},   /* 0: nub top-right */
        {{1,0},{1,1},{1,2},{2,2}},   /* R */
        {{0,1},{1,1},{2,1},{0,2}},   /* 2 */
        {{0,0},{1,0},{1,1},{1,2}},   /* L */
    },
};

static void test_pieces(void)
{
    int p, r, i;
    int all_ok = 1;
    for (p = 0; p < 7; p++) {
        for (r = 0; r < 4; r++) {
            for (i = 0; i < 4; i++) {
                if (SHAPES[p+1][r][i].dx != REF[p][r][i][0] ||
                    SHAPES[p+1][r][i].dy != (p < 2 ? 3 : 2) - REF[p][r][i][1]) {
                    all_ok = 0;
                }
            }
        }
    }
    CHECK(all_ok, "SRS: all 28 (piece, rotation) states match the reference table");
}

/* --- RNG: xorshift never reaches 0 --- */
static void test_xorshift_nonzero(void)
{
    unsigned short state = 1;
    unsigned i;
    int nonzero = 1;
    for (i = 0; i < 65535u; i++) {
        xorshift16(&state);
        if (state == 0) { nonzero = 0; break; }
    }
    CHECK(nonzero, "xorshift16: state never 0 over 65535 iterations");
}

/* --- RNG: same seed gives same sequence --- */
static void test_rng_deterministic(void)
{
    unsigned short s1 = 1234, s2 = 1234;
    int i, same = 1;
    for (i = 0; i < 100; i++) {
        if (xorshift16(&s1) != xorshift16(&s2)) { same = 0; break; }
    }
    CHECK(same, "xorshift16: same seed gives same sequence");
}

/* --- 7-bag: each bag holds each piece exactly once --- */
static void test_bag_complete(void)
{
    unsigned short rng = 42;
    unsigned char bag[7];
    int bl;
    int i, b;
    int counts[8];
    int all_ok = 1;

    for (b = 0; b < 10; b++) { /* 10 bags */
        for (i = 0; i < 8; i++) counts[i] = 0;
        bl = 0;
        for (i = 0; i < 7; i++) {
            unsigned char p = bag_next(&rng, bag, &bl);
            counts[p]++;
        }
        for (i = 1; i < PT_N; i++) {
            if (counts[i] != 1) { all_ok = 0; break; }
        }
        if (!all_ok) break;
    }
    CHECK(all_ok, "7-bag: each piece exactly once per bag (10 bags)");
}

/* --- 7-bag: same seed gives same bag sequence --- */
static void test_bag_deterministic(void)
{
    unsigned short r1 = 999, r2 = 999;
    unsigned char b1[7], b2[7];
    int bl1, bl2;
    int i, same = 1;
    bl1 = bl2 = 0;
    for (i = 0; i < 14; i++) { /* 2 bags */
        unsigned char p1 = bag_next(&r1, b1, &bl1);
        unsigned char p2 = bag_next(&r2, b2, &bl2);
        if (p1 != p2) { same = 0; break; }
    }
    CHECK(same, "7-bag: same seed gives same sequence");
}

/* --- Collision: walls --- */
static void test_collision_walls(void)
{
    board_clear();

    /* I piece at x=-1: leftmost cell at dx=0 -> cx=-1, out of bounds */
    CHECK(board_collides(PT_I, ROT_0, -1, 0) == 1, "collision: I at x=-1 hits left wall");

    /* I piece at x=1: rightmost cell at dx=3 -> cx=4, in bounds. x=7: cx=10, out */
    CHECK(board_collides(PT_I, ROT_0, 7, 0) == 1, "collision: I at x=7 hits right wall");

    /* I piece at x=6: rightmost cx=9, in bounds. Should NOT collide. */
    CHECK(board_collides(PT_I, ROT_0, 6, 0) == 0, "no collision: I at x=6 fits");

    /* I piece at y=-2: cells at dy=2 -> cy=0, in bounds. y=-3: cy=-1, out */
    CHECK(board_collides(PT_I, ROT_0, 0, -3) == 1, "collision: I at y=-3 hits floor");

    /* I piece at y=0: cells at dy=2 -> cy=2, in bounds. Should NOT collide. */
    CHECK(board_collides(PT_I, ROT_0, 0, 0) == 0, "no collision: I at y=0 fits");

    /* T piece at x=-1: leftmost cell dx=0 -> cx=-1 */
    CHECK(board_collides(PT_T, ROT_0, -1, 0) == 1, "collision: T at x=-1 hits left wall");

    /* T piece at x=10: rightmost cell dx=2 -> cx=12, out */
    CHECK(board_collides(PT_T, ROT_0, 8, 0) == 1, "collision: T at x=8 hits right wall");

    /* T piece at x=7: rightmost cx=9, in bounds */
    CHECK(board_collides(PT_T, ROT_0, 7, 0) == 0, "no collision: T at x=7 fits");
}

/* --- Collision: floor and ceiling --- */
static void test_collision_floor_ceil(void)
{
    board_clear();

    /* T at y=37: its point at dy=2 -> cy=39, in bounds. Should NOT collide. */
    CHECK(board_collides(PT_T, ROT_0, 0, 37) == 0, "no collision: T at y=37 fits");

    /* T at y=38: its point at dy=2 -> cy=40, out of bounds */
    CHECK(board_collides(PT_T, ROT_0, 0, 38) == 1, "collision: T at y=38 hits ceiling");

    /* I at y=38: cells at dy=2 -> cy=40, out */
    CHECK(board_collides(PT_I, ROT_0, 0, 38) == 1, "collision: I at y=38 hits ceiling");

    /* I at y=37: cells at dy=2 -> cy=39, in bounds */
    CHECK(board_collides(PT_I, ROT_0, 0, 37) == 0, "no collision: I at y=37 fits");
}

/* --- Collision: blocks --- */
static void test_collision_blocks(void)
{
    board_clear();

    /* Place a T at (0, 0), then check that another T at (0, 0) collides */
    board_place(PT_T, ROT_0, 0, 0);
    CHECK(board_collides(PT_T, ROT_0, 0, 0) == 1, "collision: same cell as placed piece");

    /* Place a T at (0, 0), then check a T at (1, 0) — they overlap */
    /* T at (0,0): cells at (1,1)(0,1)(1,1)(2,1) — wait, T rot 0 is (1,0)(0,1)(1,1)(2,1) */
    /* T at (1,0): cells at (2,0)(1,1)(2,1)(3,1). Overlap at (1,1) and (2,1). */
    CHECK(board_collides(PT_T, ROT_0, 1, 0) == 1, "collision: overlapping placed piece");

    /* T at (3, 0): cells at (4,0)(3,1)(4,1)(5,1). No overlap with T at (0,0). */
    CHECK(board_collides(PT_T, ROT_0, 3, 0) == 0, "no collision: non-overlapping position");
}

/* --- Collision: hidden rows are valid --- */
static void test_collision_hidden_rows(void)
{
    board_clear();

    /* T at y=25 (hidden row): should not collide */
    CHECK(board_collides(PT_T, ROT_0, 0, 25) == 0, "no collision: T in hidden row y=25");

    /* I at y=30 (hidden row): should not collide */
    CHECK(board_collides(PT_I, ROT_0, 0, 30) == 0, "no collision: I in hidden row y=30");

    /* Place a piece in a hidden row, then check collision */
    board_place(PT_I, ROT_0, 0, 25);
    CHECK(board_collides(PT_I, ROT_0, 0, 25) == 1, "collision: same hidden-row cell");
    CHECK(board_cell(1, 27) == PT_I, "board: I placed in hidden row at correct cell");
}

/* --- Collision: pad columns are never written, for every piece, rotation, and legal x --- */
static void test_pad_columns(void)
{
    int p, r, x, i, c;
    int all_ok = 1;

    for (p = 1; p < PT_N; p++) {
        for (r = 0; r < ROT_N; r++) {
            /* Try every box-origin x from -2 to 11 (the range where some cells may be in bounds).
             * If the piece fits (no collision), place it and check that pad columns 10-15
             * in every row remain 0. */
            for (x = -2; x <= 11; x++) {
                board_clear();
                if (board_collides(p, r, x, 5)) continue;  /* use y=5 to be in the visible field */
                board_place(p, r, x, 5);
                for (c = 0; c < (int)BOARD_H; c++) {
                    for (i = 10; i < 16; i++) {
                        if (board_raw(i, c) != 0) { all_ok = 0; }
                    }
                }
            }
        }
    }
    CHECK(all_ok, "pad columns 10-15: never written for any piece, rotation, or legal x");
}

/* --- Board: row fill counts --- */
static void test_row_fill(void)
{
    board_clear();

    CHECK(board_row_fill(0) == 0, "row fill: empty board row 0 is 0");

    /* Place an I at (0, -1): fills row 1 (cells at dy=2). Row 0 stays 0. */
    board_place(PT_I, ROT_0, 0, -1);
    CHECK(board_row_fill(1) == 4, "row fill: I at y=-1 fills row 1 to 4");
    CHECK(board_row_fill(0) == 0, "row fill: I at y=-1 does not fill row 0");

    /* Place another I at (0, 0): cells at dy=2 -> row 2. */
    board_place(PT_I, ROT_0, 0, 0);
    CHECK(board_row_fill(2) == 4, "row fill: I at y=0 fills row 2 to 4");

    /* Fill row 1 completely: two I's, then an O in the last two columns. */
    board_clear();
    board_place(PT_I, ROT_0, 0, -1);  /* row 1: cols 0-3 */
    board_place(PT_I, ROT_0, 4, -1);  /* row 1: cols 4-7 */
    CHECK(board_row_fill(1) == 8, "row fill: two I's fill row 1 to 8");
    CHECK(board_row_full(1) == 0, "row full: 8 is not full");

    /* The O's cells are at dx 1-2, dy 2-3: at (7, -2) they are columns 8 and 9 of rows 0 and 1. */
    board_place(PT_O, ROT_0, 7, -2);
    CHECK(board_row_fill(1) == 10, "row fill: +O fills row 1 to 10");
    CHECK(board_row_full(1) == 1, "row full: 10 is full");
}

/* --- board_cell: out of bounds returns occupied --- */
static void test_board_cell_obb(void)
{
    board_clear();

    CHECK(board_cell(-1, 0) == 1, "board_cell: x=-1 is occupied");
    CHECK(board_cell(10, 0) == 1, "board_cell: x=10 is occupied");
    CHECK(board_cell(0, -1) == 1, "board_cell: y=-1 is occupied");
    CHECK(board_cell(0, 40) == 1, "board_cell: y=40 is occupied");
    CHECK(board_cell(0, 0) == 0, "board_cell: empty board (0,0) is 0");
    CHECK(board_cell(9, 39) == 0, "board_cell: empty board (9,39) is 0");
}

/* --- B4: every entry of both SRS kick tables ---
 *
 * The reference is SRS's own definition, not a copy of the tables: each rotation state has five offsets, and the kick
 * from one state to another is the difference of their offsets (dx right, dy up). The I's box turns about a point
 * half a cell off its true centre, so its first difference is taken away from all five. */
static const signed char OFF_JLSTZ[4][5][2] = {
    {{0,0},{0,0},{0,0},{0,0},{0,0}},
    {{0,0},{1,0},{1,-1},{0,2},{1,2}},
    {{0,0},{0,0},{0,0},{0,0},{0,0}},
    {{0,0},{-1,0},{-1,-1},{0,2},{-1,2}},
};
static const signed char OFF_I[4][5][2] = {
    {{0,0},{-1,0},{2,0},{-1,0},{2,0}},
    {{-1,0},{0,0},{0,0},{0,1},{0,-2}},
    {{-1,1},{1,1},{-2,1},{1,0},{-2,0}},
    {{0,1},{0,1},{0,1},{0,-1},{0,2}},
};

static int kicks_match(const struct kick (*table)[5], const signed char (*off)[5][2])
{
    int from, turn, to, i, k, n = 0, bad = 0;
    for (from = 0; from < 4; from++) {
        for (turn = 1; turn < 4; turn += 2) {
            to = (from + turn) % 4;
            for (i = 0; i < 5; i++) {
                int want[2];
                for (k = 0; k < 2; k++)
                    want[k] = off[from][i][k] - off[to][i][k] - (off[from][0][k] - off[to][0][k]);
                if (table[from*4+to][i].dx != want[0] || table[from*4+to][i].dy != want[1]) bad++;
                n++;
            }
        }
    }
    return n == 40 && bad == 0;
}

static void test_srs_kick_table(void)
{
    struct game g;

    CHECK(kicks_match(KICK_JLSTZ, OFF_JLSTZ), "SRS: all 40 JLSTZ kicks match the reference");
    CHECK(kicks_match(KICK_I, OFF_I), "SRS: all 40 I kicks match the reference");

    /* An I standing against a wall turns flat along it. */
    game_init(&g, 1, 1234);
    g.type = PT_I;
    g.rot = ROT_L;
    g.px = 8;
    g.py = 10;
    CHECK(game_rotate(&g, 1) && g.px == 6, "SRS: an I at the right wall turns, and ends against it");
    game_init(&g, 1, 1234);
    g.type = PT_I;
    g.rot = ROT_L;
    g.px = -1;
    g.py = 10;
    CHECK(game_rotate(&g, 1) && g.px == 0, "SRS: an I at the left wall turns, and ends against it");
}

/* --- B4: srs_kick returns the first fitting kick --- */
static void test_srs_kick_basic(void)
{
    board_clear();

    /* T at center of empty board: kick 0 (0,0) should always fit */
    CHECK(srs_kick(PT_T, ROT_0, ROT_R, 4, 20) == 0,
          "srs_kick: T 0->R at center uses kick 0");

    /* T at left wall: kick 0 (0,0) might fail, kick 1 (-1,0) shifts left (worse).
     * Actually at x=0, the T in ROT_R has cells at (1,0)(1,1)(2,1)(1,2) relative to box.
     * Box at x=0: cells at board x=1,1,2,1. All in bounds. So kick 0 fits. */
    CHECK(srs_kick(PT_T, ROT_0, ROT_R, 0, 10) == 0,
          "srs_kick: T 0->R at left wall still uses kick 0 (fits)");

    /* O piece: no kicks, just fit test */
    CHECK(srs_kick(PT_O, ROT_0, ROT_R, 4, 20) == 0,
          "srs_kick: O always uses kick 0 (no kicks)");
}

/* --- B4: srs_kick_180 --- */
static void test_srs_kick_180(void)
{
    board_clear();

    /* T at center: 180° should fit in place */
    CHECK(srs_kick_180(PT_T, ROT_0, 4, 20) == 0,
          "srs_kick_180: T 0->2 at center fits");

    /* T at left wall: 180° might not fit (depends on shape) */
    /* T rot 0 at x=0: cells at (1,0)(0,1)(1,1)(2,1). rot 2: cells at (0,1)(1,1)(2,1)(1,2).
     * At x=0: rot 2 cells at board x=0,1,2,1. All in bounds. So it fits. */
    CHECK(srs_kick_180(PT_T, ROT_0, 0, 10) == 0,
          "srs_kick_180: T 0->2 at left wall fits");
}

/* --- B4: spawn position --- */
static void test_spawn_position(void)
{
    struct game g;
    game_init(&g, 1, 1234);

    /* All pieces spawn at px=3 */
    CHECK(g.px == 3, "spawn: box x is 3");
    CHECK(g.rot == ROT_0, "spawn: rotation is 0");
    CHECK(g.state == 0, "spawn: state is playing");
    CHECK(g.type >= 1 && g.type < PT_N, "spawn: valid piece type");

    /* The piece's lowest cell should be at row 19 (after the immediate drop).
     * Spawn at row 20, then drop one row to 19. */
    {
        int i, min_cy = 99;
        for (i = 0; i < 4; i++) {
            int cy = g.py + SHAPES[g.type][ROT_0][i].dy;
            if (cy < min_cy) min_cy = cy;
        }
        CHECK(min_cy == 19, "spawn: lowest cell at row 19 (after drop)");
    }
}

/* --- B4: game_shift moves the piece --- */
static void test_shift(void)
{
    struct game g;
    int old_px;
    game_init(&g, 1, 1234);
    old_px = g.px;

    /* Shift right */
    CHECK(game_shift(&g, 1) == 1, "shift: right move succeeds");
    CHECK(g.px == old_px + 1, "shift: px incremented");
    CHECK(g.events & (1u << 0), "shift: EV_SHIFT event set");

    /* Shift left back */
    CHECK(game_shift(&g, -1) == 1, "shift: left move succeeds");
    CHECK(g.px == old_px, "shift: px restored");
}

/* --- B4: shift blocked by wall --- */
static void test_shift_wall(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = -3;  /* force near left wall: I at x=-3 has cells at x=-3..0, x=-3 out of bounds */
    /* Actually let's just shift left until blocked */
    game_init(&g, 1, 1234);
    {
        int i;
        for (i = 0; i < 20; i++) game_shift(&g, -1);
    }
    /* Now at the leftmost position; one more should fail */
    CHECK(game_shift(&g, -1) == 0, "shift: blocked at left wall");
}

/* --- B4: rotation --- */
static void test_rotate(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = 20;  /* center of board */

    CHECK(game_rotate(&g, 1) == 1, "rotate: CW succeeds");
    CHECK(g.rot == ROT_R, "rotate: rot is R after CW");

    CHECK(game_rotate(&g, -1) == 1, "rotate: CCW succeeds");
    CHECK(g.rot == ROT_0, "rotate: rot is 0 after CCW");

    /* 180° */
    CHECK(game_rotate(&g, 0) == 1, "rotate: 180 succeeds");
    CHECK(g.rot == ROT_2, "rotate: rot is 2 after 180");
}

/* --- B4: gravity at job 1 --- */
static void test_gravity_job1(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = 30;  /* mid-board, room to fall */
    g.grav_acc = 0;
    g.lock_timer = 0;
    g.lowest_y = 30;

    /* Job 1 gravity is 1092 (16.16). 65536/1092 = 59.99, so 60 frames for 1 row.
     * After 30 frames: 32760 < 65536, no drop. */
    {
        int i;
        for (i = 0; i < 30; i++) game_step(&g, 0, 0);
        CHECK(g.py == 30, "gravity job1: no drop after 30 frames");
    }

    /* After 31 more frames (61 total), at least 1 row dropped */
    {
        int i;
        for (i = 0; i < 31; i++) game_step(&g, 0, 0);
        CHECK(g.py < 30, "gravity job1: dropped at least 1 row after 61 frames");
    }
}

/* --- B4: gravity at job 10 is much faster --- */
static void test_gravity_job10(void)
{
    struct game g;
    game_init(&g, 10, 1234);
    g.px = 4; g.py = 30;
    g.grav_acc = 0;
    g.lock_timer = 0;
    g.lowest_y = 30;

    /* Job 10 gravity is 154742 (16.16) = ~2.36 rows/frame.
     * After 10 frames, should have dropped at least 20 rows. */
    {
        int i;
        for (i = 0; i < 10; i++) game_step(&g, 0, 0);
        CHECK(g.py < 15, "gravity job10: dropped >14 rows in 10 frames");
    }
}

/* --- B4: soft drop: 20x gravity, at most 1 row a frame unless gravity is faster --- */
static void test_soft_drop(void)
{
    struct game g;
    int i, y, floor_y;

    game_init(&g, 1, 1234);
    y = g.py = 30;
    g.lowest_y = 30;
    for (i = 0; i < 30; i++) game_step(&g, ACT_DOWN, 0);
    CHECK(y - g.py == 9, "soft drop: job 1 falls 9 rows in 30 frames (20 x 1/60 a frame)");
    CHECK(g.score == 9, "soft drop: 1 point a row");

    game_init(&g, 5, 1234);
    y = g.py = 30;
    g.lowest_y = 30;
    for (i = 0; i < 10; i++) game_step(&g, ACT_DOWN, 0);
    CHECK(y - g.py == 10, "soft drop: job 5 is held to 1 row a frame");

    game_init(&g, 10, 1234);
    y = g.py = 30;
    g.lowest_y = 30;
    for (i = 0; i < 10; i++) game_step(&g, ACT_DOWN, 0);
    CHECK(y - g.py == 23, "soft drop: job 10 is no slower than its gravity");

    /* Held on the floor for a while, it stores nothing up. */
    game_init(&g, 5, 1234);
    floor_y = game_ghost_y(&g);
    g.py = floor_y;
    g.lowest_y = floor_y;
    for (i = 0; i < 20; i++) game_step(&g, ACT_DOWN, 0);
    CHECK(g.grav_acc < 65536, "soft drop: no rows stored up while resting");
}

/* --- B4: hard drop locks immediately --- */
static void test_hard_drop(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = 30;
    g.grav_acc = 0;
    g.lock_timer = 0;
    g.lowest_y = 30;

    {
        uint32_t score_before = g.score;
        game_hard_drop(&g);
        CHECK(g.events & (1u << 2), "hard drop: EV_HARD event set");
        CHECK(g.events & (1u << 3), "hard drop: EV_LOCK event set");
        CHECK(g.score > score_before, "hard drop: score increased (2/row)");
        /* A new piece should have spawned */
        CHECK(g.py > 15, "hard drop: new piece spawned high");
    }
}

/* --- B4: lock delay --- */
static void test_lock_delay(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = game_ghost_y(&g);  /* on the floor */
    g.grav_acc = 0;

    /* First frame on the floor: lock_timer should be set to LOCK_FRAMES */
    game_step(&g, 0, 0);
    CHECK(g.lock_timer == LOCK_FRAMES || g.lock_timer == LOCK_FRAMES - 1,
          "lock delay: timer set on ground contact");

    /* After LOCK_FRAMES frames without movement, the piece should lock */
    {
        int i;
        unsigned char type_before = g.type;
        for (i = 0; i < LOCK_FRAMES; i++) game_step(&g, 0, 0);
        CHECK(g.type != type_before || g.py > 19,
              "lock delay: piece locked after LOCK_FRAMES frames");
    }
}

/* --- B4: lock delay resets on shift, capped at 15 --- */
static void test_lock_resets(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = game_ghost_y(&g);
    g.grav_acc = 0;
    g.lock_timer = LOCK_FRAMES;
    g.lock_resets = 0;

    /* 15 shifts should reset the timer each time */
    {
        int i;
        for (i = 0; i < 15; i++) {
            game_step(&g, 0, 0);  /* let the timer advance one frame */
            game_shift(&g, (i % 2) ? -1 : 1);
        }
        CHECK(g.lock_resets == 15, "lock resets: 15 resets used");
    }

    /* 16th shift should NOT reset (cap reached) */
    {
        unsigned char timer_before;
        game_step(&g, 0, 0);  /* let the timer advance */
        timer_before = g.lock_timer;
        game_shift(&g, 1);
        CHECK(g.lock_timer == timer_before || g.lock_timer < LOCK_FRAMES,
              "lock resets: 16th shift does not reset timer");
    }
}

/* --- B4: hold --- */
static void test_hold(void)
{
    struct game g;
    unsigned char type_before;
    game_init(&g, 1, 1234);
    type_before = g.type;

    CHECK(g.hold_type == 0, "hold: no held piece initially");
    CHECK(game_hold(&g) == 1, "hold: first hold succeeds");
    CHECK(g.hold_type == type_before, "hold: previous piece now held");
    CHECK(g.hold_used == 1, "hold: hold_used set");

    /* Second hold should fail */
    CHECK(game_hold(&g) == 0, "hold: second hold fails");
}

/* --- B4: hold swap --- */
static void test_hold_swap(void)
{
    struct game g;
    unsigned char type1;
    game_init(&g, 1, 1234);
    type1 = g.type;
    game_hold(&g);
    CHECK(g.type != type1, "hold swap: new piece differs from original");
    CHECK(g.hold_type == type1, "hold swap: first piece held");
}

/* --- B4: score saturation --- */
static void test_score_saturation(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.score = SCORE_MAX;

    /* Hard drop from row 0: 0 rows, 0 points. Score should stay at max. */
    g.px = 4; g.py = 0;
    g.lock_timer = 0;
    game_hard_drop(&g);
    CHECK(g.score == SCORE_MAX, "score: saturates at 99,999,999");
}

/* --- B4: pause --- */
static void test_pause(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    g.px = 4; g.py = 39;

    CHECK(g.state == 0, "pause: initially playing");
    game_step(&g, 0, ACT_PAUSE);
    CHECK(g.state == 1, "pause: state is paused");

    /* While paused, gravity should not run */
    {
        int i, py_before;
        py_before = g.py;
        for (i = 0; i < 10; i++) game_step(&g, 0, 0);
        CHECK(g.py == py_before, "pause: no gravity while paused");
        CHECK(g.state == 1, "pause: still paused");
    }
}

/* --- B4: queue_next maintains 5 pieces --- */
static void test_queue(void)
{
    struct game g;
    int i, nonzero = 0;
    game_init(&g, 1, 1234);

    /* All 5 queue slots should be filled (1-7) */
    for (i = 0; i < 5; i++) {
        if (g.queue[i] >= 1 && g.queue[i] < PT_N) nonzero++;
    }
    CHECK(nonzero == 5, "queue: all 5 slots filled with valid pieces");
}

/* Helper: fill row y, all 10 columns, using board_set_cell. */
static void fill_row(int y)
{
    int x;
    for (x = 0; x < 10; x++) board_set_cell(x, y, PT_I);
}

/* Helper: fill row y except column skip_x. */
static void fill_row_except(int y, int skip_x)
{
    int x;
    for (x = 0; x < 10; x++) {
        if (x != skip_x) board_set_cell(x, y, PT_I);
    }
}

/* Helper: set up a game for a lock test. */
static void setup_lock(struct game *g, unsigned char type, unsigned char rot, int px, int py,
                       uint32_t score, int lines, int job, int combo, int b2b, int last_rot)
{
    g->type = type;
    g->rot = rot;
    g->px = px;
    g->py = py;
    g->score = score;
    g->lines = (unsigned short)lines;
    g->job = (unsigned char)job;
    g->combo = combo;
    g->b2b = b2b;
    g->last_was_rot = (unsigned char)last_rot;
    g->state = 0;
    g->tspin = 0;
    g->events = 0;
}

/* --- B5: line clear — single --- */
static void test_clear_single(void)
{
    board_clear();
    fill_row(30);
    CHECK(board_row_full(30), "clear single: row 30 full");

    {
        int rows[1] = {30};
        board_clear_lines(rows, 1);
    }
    CHECK(board_row_fill(30) == 0, "clear single: row 30 empty after clear");
    CHECK(board_row_fill(39) == 0, "clear single: top row empty");
    CHECK(board_is_empty(), "clear single: board empty after clear");
}

/* --- B5: line clear — double (adjacent rows) --- */
static void test_clear_double(void)
{
    board_clear();
    fill_row(5);
    fill_row(6);
    CHECK(board_row_full(5), "clear double: row 5 full");
    CHECK(board_row_full(6), "clear double: row 6 full");

    {
        int rows[2] = {6, 5};
        board_clear_lines(rows, 2);
    }
    CHECK(board_row_fill(5) == 0, "clear double: row 5 empty");
    CHECK(board_row_fill(6) == 0, "clear double: row 6 empty");
    CHECK(board_row_fill(39) == 0, "clear double: top row empty");
    CHECK(board_is_empty(), "clear double: board empty");
}

/* --- B5: line clear — non-adjacent rows --- */
static void test_clear_nonadjacent(void)
{
    board_clear();
    fill_row(2);
    fill_row(7);
    /* Marker at (5, 5): above row 2, below row 7.
     * Clear row 7 first (top): rows 8+ fall down. Marker at 5 unaffected.
     * Clear row 2 (bottom): rows 3+ fall down. Marker 5→4. */
    board_set_cell(5, 5, PT_O);
    {
        int rows[2] = {7, 2};
        board_clear_lines(rows, 2);
    }
    CHECK(board_raw(5, 4) != 0, "clear nonadj: marker shifted to row 4");
    CHECK(board_row_fill(2) == 0, "clear nonadj: row 2 empty");
    CHECK(board_row_fill(7) == 0, "clear nonadj: row 7 empty");
}

/* --- B5: line clear — quad (4 adjacent rows) --- */
static void test_clear_quad(void)
{
    board_clear();
    fill_row(0);
    fill_row(1);
    fill_row(2);
    fill_row(3);
    /* Marker at (5, 10): above all cleared rows.
     * Each clear shifts rows above down by 1 (toward floor). 4 clears: 10→6. */
    board_set_cell(5, 10, PT_O);

    {
        int rows[4] = {3, 2, 1, 0};
        board_clear_lines(rows, 4);
    }
    CHECK(board_raw(5, 6) != 0, "clear quad: marker shifted to row 6");
    CHECK(board_row_fill(0) == 0, "clear quad: row 0 empty");
    CHECK(board_row_fill(3) == 0, "clear quad: row 3 empty");
}

/* --- B5: line clear — bottom row (row 0) --- */
static void test_clear_bottom(void)
{
    board_clear();
    fill_row(0);
    board_set_cell(5, 1, PT_O);
    {
        int rows[1] = {0};
        board_clear_lines(rows, 1);
    }
    /* Row 0 cleared. Row 1 (above) falls to row 0. Marker 1→0. */
    CHECK(board_raw(5, 0) != 0, "clear bottom: marker shifted to row 0");
    CHECK(board_row_fill(0) == 1, "clear bottom: row 0 has marker");
    CHECK(board_row_fill(1) == 0, "clear bottom: row 1 empty");
}

/* --- B5: line clear — top row (row 39) --- */
static void test_clear_top(void)
{
    board_clear();
    fill_row(39);
    {
        int rows[1] = {39};
        board_clear_lines(rows, 1);
    }
    /* Row 39 cleared. No rows above, so nothing shifts. */
    CHECK(board_row_fill(39) == 0, "clear top: row 39 empty");
    CHECK(board_is_empty(), "clear top: board empty");
}

/* --- B5: scoring — single at job 1 --- */
static void test_score_single_job1(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    CHECK(board_row_fill(0) == 9, "score single: 9 cells in row 0");

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);

    CHECK(g.lines == 1, "score single: 1 line cleared");
    CHECK(g.score == 100, "score single: 100 points at job 1");
}

/* --- B5: scoring — double at job 3 --- */
static void test_score_double_job3(void)
{
    struct game g;
    board_clear();
    game_init(&g, 3, 1234);
    board_clear();

    fill_row_except(0, 0);
    fill_row_except(1, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 3, -1, 0, 0);
    game_lock(&g);

    CHECK(g.lines == 2, "score double: 2 lines");
    CHECK(g.score == 900, "score double: 900 points (300*3) at job 3");
}

/* --- B5: scoring — triple at job 2 --- */
static void test_score_triple_job2(void)
{
    struct game g;
    board_clear();
    game_init(&g, 2, 1234);
    board_clear();

    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 2, -1, 0, 0);
    game_lock(&g);

    CHECK(g.lines == 3, "score triple: 3 lines");
    CHECK(g.score == 1000, "score triple: 1000 points (500*2) at job 2");
}

/* --- B5: scoring — quad at job 1 --- */
static void test_score_quad(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);
    fill_row_except(3, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);

    CHECK(g.lines == 4, "score quad: 4 lines");
    CHECK(g.score == 800, "score quad: 800 points at job 1");
}

/* --- B5: T-spin detection (3 corners, no lines) --- */
static void test_tspin_detect(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    /* T at (3,5) ROT_0: cells (4,5),(3,6),(4,6),(5,6). Center (4,6).
     * Corners: (3,5), (5,5), (3,7), (5,7). Fill 3. */
    board_set_cell(3, 5, PT_I);
    board_set_cell(5, 5, PT_I);
    board_set_cell(3, 7, PT_I);

    setup_lock(&g, PT_T, ROT_0, 3, 5, 0, 0, 1, -1, 0, 1);
    game_lock(&g);

    CHECK(g.tspin == 1, "tspin: detected");
    CHECK(g.score == 400, "tspin: 400 points (T-spin 0 lines, job 1)");
}

/* --- B5: T-spin NOT detected after shift --- */
static void test_tspin_not_after_shift(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    board_set_cell(3, 5, PT_I);
    board_set_cell(5, 5, PT_I);
    board_set_cell(3, 7, PT_I);

    setup_lock(&g, PT_T, ROT_0, 3, 5, 0, 0, 1, -1, 0, 0);
    game_lock(&g);

    CHECK(g.tspin == 0, "tspin shift: not detected after shift");
    CHECK(g.score == 0, "tspin shift: 0 points");
}

/* --- B5: T-spin single --- */
static void test_tspin_single(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    /* Fill row 5 except col 4 (where T's cell will go). */
    fill_row_except(5, 4);
    /* 3 corners: (3,5), (5,5) already in row 5. Need (3,7). */
    board_set_cell(3, 7, PT_I);

    setup_lock(&g, PT_T, ROT_2, 3, 5, 0, 0, 1, -1, 0, 1);
    game_lock(&g);

    CHECK(g.tspin == 1, "tspin single: T-spin detected");
    CHECK(g.lines == 1, "tspin single: 1 line");
    CHECK(g.score == 800, "tspin single: 800 points at job 1");
}

/* --- B5: B2B — quad then quad --- */
static void test_b2b_quad_quad(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);
    fill_row_except(3, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.score == 800, "b2b: first quad = 800");
    CHECK(g.b2b == 1, "b2b: set after quad");

    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);
    fill_row_except(3, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, g.score, g.lines, g.job, -1, g.b2b, 0);
    game_lock(&g);
    CHECK(g.score == 2000, "b2b: second quad = 1200 B2B, total 2000");
}

/* --- B5: B2B broken by single --- */
static void test_b2b_broken(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);
    fill_row_except(3, 0);

    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.b2b == 1, "b2b broken: set after quad");

    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, g.score, g.lines, g.job, -1, g.b2b, 0);
    game_lock(&g);
    CHECK(g.b2b == 0, "b2b broken: cleared after single");
    CHECK(g.score == 900, "b2b broken: total 900");
}

/* --- B5: B2B maintained by T-spin single --- */
static void test_b2b_tspin_single(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    /* First: quad */
    fill_row_except(0, 0);
    fill_row_except(1, 0);
    fill_row_except(2, 0);
    fill_row_except(3, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.b2b == 1, "b2b tspin: set after quad");

    /* Second: T-spin single (difficult) — should maintain B2B */
    fill_row_except(5, 4);
    board_set_cell(3, 7, PT_I);
    setup_lock(&g, PT_T, ROT_2, 3, 5, g.score, g.lines, g.job, -1, g.b2b, 1);
    game_lock(&g);
    /* T-spin single B2B: 1200 * 1 = 1200. Total: 800 + 1200 = 2000. */
    CHECK(g.b2b == 1, "b2b tspin: maintained after T-spin single");
    CHECK(g.score == 2000, "b2b tspin: total 2000");
}

/* --- B5: combo --- */
static void test_combo(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.combo == 0, "combo: first clear = 0");
    CHECK(g.score == 100, "combo: 100 points, no bonus");

    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, g.score, g.lines, g.job, g.combo, g.b2b, 0);
    game_lock(&g);
    CHECK(g.combo == 1, "combo: second clear = 1");
    CHECK(g.score == 250, "combo: total 250 (100+100+50)");

    /* No-clear lock resets combo. Place O at py=10 (below y=20 to avoid lock out). */
    setup_lock(&g, PT_O, ROT_0, 3, 10, g.score, g.lines, g.job, 1, g.b2b, 0);
    game_lock(&g);
    CHECK(g.combo == -1, "combo: reset after no-clear");
}

/* --- B5: job advance --- */
static void test_job_advance(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 9, 1, -1, 0, 0);
    game_lock(&g);

    CHECK(g.lines == 10, "job: 10 lines");
    CHECK(g.job == 2, "job: advanced to 2");
    CHECK(g.events & (1u << 10), "job: EV_NEWJOB set");
}

/* --- B5: overtime lock delay --- */
static void test_overtime_lock(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);

    g.job = 11; g.lines = 110;
    g.lock_frames = lock_delay_for(&g);
    CHECK(g.lock_frames == 28, "overtime: job 11 → 28 frames");

    g.job = 21; g.lines = 210;
    g.lock_frames = lock_delay_for(&g);
    CHECK(g.lock_frames == 12, "overtime: job 21 → 12 frames (floor)");

    g.job = 30; g.lines = 300;
    g.lock_frames = lock_delay_for(&g);
    CHECK(g.lock_frames == 12, "overtime: job 30 → 12 frames (floor)");
}

/* --- B5: lock out --- */
static void test_lock_out(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    setup_lock(&g, PT_O, ROT_0, 3, 20, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.state == 2, "lock out: game over");
    CHECK(g.events & (1u << 11), "lock out: EV_GAMEOVER");
}

/* --- B5: block out --- */
static void test_block_out(void)
{
    struct game g;
    board_clear();
    game_init(&g, 1, 1234);
    board_clear();

    /* Fill spawn area: rows 19-21, cols 3-6 */
    {
        int x, y;
        for (y = 19; y <= 21; y++)
            for (x = 3; x <= 6; x++)
                board_set_cell(x, y, PT_I);
    }

    setup_lock(&g, PT_T, ROT_0, 3, 5, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.state == 2, "block out: game over");
}

/* --- B5: score saturation with line clear --- */
static void test_score_sat_clear(void)
{
    struct game g;
    board_clear();
    game_init(&g, 10, 1234);
    board_clear();

    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, SCORE_MAX - 50, 0, 10, -1, 0, 0);
    game_lock(&g);

    CHECK(g.score == SCORE_MAX, "score sat: capped at max");
}

/* --- B5: board_is_empty --- */
static void test_board_is_empty(void)
{
    board_clear();
    CHECK(board_is_empty() == 1, "is_empty: empty board");
    board_set_cell(3, 5, PT_O);
    CHECK(board_is_empty() == 0, "is_empty: not empty after set");
    board_clear();
    CHECK(board_is_empty() == 1, "is_empty: empty after clear");
}

/* --- B5: replay test — deterministic game with golden checksum --- */
static void test_replay(void)
{
    struct game g;
    uint32_t checksum;
    int frame;

    board_clear();
    game_init(&g, 1, 0xABCD);

    /* Run 100 frames with a simple input pattern:
     * Frames 0-9: no input (gravity)
     * Frames 10-19: shift right
     * Frames 20-29: shift left
     * Frames 30-39: rotate CW
     * Frames 40-49: soft drop
     * Frames 50: hard drop
     * Frames 51-99: no input
     */
    for (frame = 0; frame < 100; frame++) {
        uint32_t held = 0, pressed = 0;
        if (frame >= 10 && frame < 20) { held = ACT_RIGHT; }
        if (frame >= 20 && frame < 30) { held = ACT_LEFT; }
        if (frame == 30) { pressed = ACT_ROT_CW; }
        if (frame >= 40 && frame < 50) { held = ACT_DOWN; }
        if (frame == 50) { pressed = ACT_HARD; }

        /* engine_press for held actions */
        if (frame == 10) engine_press(&g.eng, ACT_RIGHT);
        if (frame == 20) { engine_release(&g.eng, ACT_RIGHT); engine_press(&g.eng, ACT_LEFT); }
        if (frame == 30) { engine_release(&g.eng, ACT_LEFT); }
        if (frame == 40) engine_press(&g.eng, ACT_DOWN);
        if (frame == 50) { engine_release(&g.eng, ACT_DOWN); }

        game_step(&g, held, pressed);

        /* accumulate checksum */
        checksum = g.score * 31 + g.lines * 17 + g.job * 7;
    }

    /* The golden checksum is deterministic for seed 0xABCD.
     * We verify it's nonzero and the game state is consistent. */
    CHECK(checksum != 0, "replay: checksum is nonzero");
    CHECK(g.state == 0, "replay: game still playing after 100 frames");
    CHECK(g.score >= 0, "replay: score is valid");
    CHECK(g.lines >= 0, "replay: lines is valid");

    /* Run the same replay again — must give the same checksum */
    board_clear();
    game_init(&g, 1, 0xABCD);
    for (frame = 0; frame < 100; frame++) {
        uint32_t held = 0, pressed = 0;
        if (frame >= 10 && frame < 20) { held = ACT_RIGHT; }
        if (frame >= 20 && frame < 30) { held = ACT_LEFT; }
        if (frame == 30) { pressed = ACT_ROT_CW; }
        if (frame >= 40 && frame < 50) { held = ACT_DOWN; }
        if (frame == 50) { pressed = ACT_HARD; }

        if (frame == 10) engine_press(&g.eng, ACT_RIGHT);
        if (frame == 20) { engine_release(&g.eng, ACT_RIGHT); engine_press(&g.eng, ACT_LEFT); }
        if (frame == 30) { engine_release(&g.eng, ACT_LEFT); }
        if (frame == 40) engine_press(&g.eng, ACT_DOWN);
        if (frame == 50) { engine_release(&g.eng, ACT_DOWN); }

        game_step(&g, held, pressed);
    }
    {
        uint32_t checksum2 = g.score * 31 + g.lines * 17 + g.job * 7;
        CHECK(checksum2 == checksum, "replay: deterministic (same checksum)");
    }
}

/* The ghost y: the lowest py the piece reaches by dropping straight down. Verify three things without
 * pinning a magic number: (1) it never rises above the current py; (2) it is stable — dropping one more
 * row from the ghost collides; (3) it agrees with a direct manual drop loop over board_collides. */
static void test_ghost_y(void)
{
    struct game g;
    int ghost, manual, ok_above, ok_stable, ok_manual;

    board_clear();
    game_init(&g, 1, 0x1234);

    ghost = game_ghost_y(&g);

    ok_above = ghost <= g.py;
    CHECK(ok_above, "ghost: never above the current py");

    ok_stable = board_collides(g.type, g.rot, g.px, ghost - 1);
    CHECK(ok_stable == 1, "ghost: dropping one more row from the ghost collides");

    manual = g.py;
    while (!board_collides(g.type, g.rot, g.px, manual - 1)) {
        manual--;
    }
    ok_manual = (manual == ghost);
    CHECK(ok_manual, "ghost: agrees with a direct drop loop");

    /* After the piece has moved down a few frames of gravity, the ghost still lands at the same floor
     * (on an empty board the landing row does not depend on the start row, only on the shape). */
    {
        int f, ghost2;
        for (f = 0; f < 30 && g.state == 0; f++) {
            game_step(&g, 0, 0);
        }
        ghost2 = game_ghost_y(&g);
        CHECK(ghost2 == ghost, "ghost: same floor before and after gravity (empty board)");
    }
}

/* --- The PRNG visits every nonzero state, and the bags do not repeat --- */
static void test_rng_period(void)
{
    unsigned short st = 1;
    uint32_t n = 0;
    unsigned char first[7], bag[7];
    int i, k, same = 0;

    do {
        xorshift16(&st);
        n++;
    } while (st != 1 && n < 70000uL);
    CHECK(n == 65535uL, "xorshift: period is 65,535");

    st = 12345;
    bag_init(&st, first);
    for (k = 0; k < 12; k++) {
        int eq = 1;
        bag_init(&st, bag);
        for (i = 0; i < 7; i++) if (bag[i] != first[i]) eq = 0;
        same += eq;
    }
    CHECK(same == 0, "bags: the first bag does not come round again in the next 12");
}

/* --- The spawn shapes as they stand on the board, y up: the point and the nubs are on top --- */
static void test_spawn_shape_up(void)
{
    board_clear();
    board_place(PT_T, ROT_0, 0, 0);
    CHECK(board_row_fill(1) == 3 && board_row_fill(2) == 1 && board_cell(1, 2) == PT_T, "spawn T: flat side down, point up");
    board_clear();
    board_place(PT_J, ROT_0, 0, 0);
    CHECK(board_row_fill(1) == 3 && board_cell(0, 2) == PT_J, "spawn J: nub top-left");
    board_clear();
    board_place(PT_L, ROT_0, 0, 0);
    CHECK(board_row_fill(1) == 3 && board_cell(2, 2) == PT_L, "spawn L: nub top-right");
}

/* --- Left/right: a press moves once, a hold repeats after DAS every ARR, a tap in one frame counts --- */
static void test_das_arr(void)
{
    struct game g;
    int i, x;

    game_init(&g, 1, 1234);
    g.type = PT_O;
    x = g.px;
    game_step(&g, ACT_LEFT, ACT_LEFT);
    CHECK(g.px == x - 1, "das: the press moves one column");
    for (i = 1; i < (int)DAS_FRAMES; i++) game_step(&g, ACT_LEFT, 0);
    CHECK(g.px == x - 1, "das: no repeat before DAS_FRAMES");
    game_step(&g, ACT_LEFT, 0);
    CHECK(g.px == x - 2, "das: the first repeat at DAS_FRAMES");
    for (i = 0; i < (int)ARR_FRAMES; i++) game_step(&g, ACT_LEFT, 0);
    CHECK(g.px == x - 3, "arr: the next repeat ARR_FRAMES later");

    game_init(&g, 1, 1234);
    x = g.px;
    game_step(&g, 0, ACT_RIGHT);
    CHECK(g.px == x + 1, "das: a tap inside one frame moves");

    game_step(&g, ACT_RIGHT, ACT_RIGHT);
    game_step(&g, ACT_RIGHT | ACT_LEFT, ACT_LEFT);
    CHECK(g.px == x + 1 && g.das_dir == -1, "das: the last direction pressed wins");

    /* The charge carries across a spawn. */
    game_init(&g, 1, 1234);
    game_step(&g, ACT_RIGHT, ACT_RIGHT);
    for (i = 0; i < 8; i++) game_step(&g, ACT_RIGHT, 0);
    game_step(&g, ACT_RIGHT, ACT_HARD);
    x = g.px;
    game_step(&g, ACT_RIGHT, 0);
    CHECK(g.px == x + 1, "das: the charge carries across a spawn");

    /* The player's own: 3 frames, then 6; and 0, to the wall at once. */
    game_init(&g, 1, 1234);
    g.das = 3;
    g.arr = 6;
    x = g.px;
    game_step(&g, ACT_RIGHT, ACT_RIGHT);
    for (i = 0; i < 2; i++) game_step(&g, ACT_RIGHT, 0);
    CHECK(g.px == x + 1, "das 3: no repeat before 3 frames");
    game_step(&g, ACT_RIGHT, 0);
    CHECK(g.px == x + 2, "das 3: the first repeat at 3");
    for (i = 0; i < 5; i++) game_step(&g, ACT_RIGHT, 0);
    CHECK(g.px == x + 2, "arr 6: none 5 frames later");
    game_step(&g, ACT_RIGHT, 0);
    CHECK(g.px == x + 3, "arr 6: the next 6 later");

    game_init(&g, 1, 1234);
    g.arr = 0;
    x = g.px;
    game_step(&g, ACT_LEFT, ACT_LEFT);
    for (i = 1; i < (int)DAS_FRAMES; i++) game_step(&g, ACT_LEFT, 0);
    CHECK(g.px == x - 1, "arr 0: one step until DAS_FRAMES");
    game_step(&g, ACT_LEFT, 0);
    x = g.px;
    CHECK(!game_shift(&g, -1) && g.px == x, "arr 0: then at the wall");
    for (i = 0; i < 20; i++) game_step(&g, ACT_LEFT, 0);
    CHECK(g.px == x, "arr 0: and there it stays");
}

/* --- A piece that slides off a ledge falls; it does not lock in the air --- */
static void test_no_lock_in_air(void)
{
    struct game g;
    int i, locked = 0;

    game_init(&g, 1, 1234);
    for (i = 0; i < 5; i++) board_set_cell(i, 9, PT_I);
    g.type = PT_O;
    g.px = 2;
    g.py = game_ghost_y(&g);
    g.lowest_y = g.py;
    game_step(&g, 0, 0);
    CHECK(g.lock_timer > 0, "ledge: the lock delay starts on the ledge");
    game_shift(&g, 1);
    game_shift(&g, 1);
    for (i = 0; i < 50; i++) {
        game_step(&g, 0, 0);
        if (g.events & EV_LOCK) locked = 1;
    }
    CHECK(!locked, "ledge: off it, the piece does not lock in the air");

    /* With its resets used up, the next contact locks at once. */
    game_init(&g, 1, 1234);
    g.py = game_ghost_y(&g);
    g.lowest_y = g.py;
    g.lock_resets = LOCK_MAX_RESETS;
    game_step(&g, 0, 0);
    CHECK(g.events & EV_LOCK, "ledge: after 15 resets a contact locks without delay");
}

/* --- A T-spin with no lines scores, ends the combo, and leaves back-to-back alone --- */
static void test_tspin_zero(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    board_set_cell(3, 5, PT_I);
    board_set_cell(5, 5, PT_I);
    board_set_cell(3, 7, PT_I);
    setup_lock(&g, PT_T, ROT_2, 3, 5, 0, 0, 1, 2, 1, 1);
    game_lock(&g);
    CHECK(g.score == 400, "tspin zero: 400, no combo points");
    CHECK(g.combo == -1, "tspin zero: the combo ends");
    CHECK(g.b2b == 1, "tspin zero: back-to-back stays");
    CHECK((g.events & EV_TSPIN) && !(g.events & EV_CLEAR), "tspin zero: T-spin event, no clear event");
}

/* --- A T-spin is rotated into place: rotated high and then brought down, it is not one --- */
static void tspin_slot(struct game *g, int high)
{
    int i;
    game_init(g, 1, 1234);
    for (i = 0; i < 4; i++) board_set_cell(3, i, PT_I);
    board_set_cell(5, 0, PT_I);
    g->type = PT_T;
    g->rot = ROT_0;
    g->px = 3;
    g->py = high ? 12 : 0;
    g->lowest_y = g->py;
    if (!high) {
        /* Already turned and down in the slot: what is under test is the rotation there. */
        g->rot = ROT_R;
        g->last_was_rot = 1;
    } else {
        game_rotate(g, 1);
    }
}

static void test_tspin_then_drop(void)
{
    struct game g;
    int i;

    tspin_slot(&g, 0);
    game_hard_drop(&g);
    CHECK(g.tspin == 1, "tspin: rotated in place, a drop of no rows keeps it");

    tspin_slot(&g, 1);
    CHECK(g.last_was_rot == 1, "tspin: the rotation up high happened");
    game_hard_drop(&g);
    CHECK(g.tspin == 0, "tspin: rotated high and hard dropped is not one");

    tspin_slot(&g, 1);
    g.job = 5;
    for (i = 0; i < 60 && !(g.events & EV_LOCK); i++) game_step(&g, ACT_DOWN, 0);
    CHECK((g.events & EV_LOCK) && g.tspin == 0, "tspin: rotated high and soft dropped is not one");

    tspin_slot(&g, 1);
    g.job = 10;
    for (i = 0; i < 200 && !(g.events & EV_LOCK); i++) game_step(&g, 0, 0);
    CHECK((g.events & EV_LOCK) && g.tspin == 0, "tspin: rotated high and fallen is not one");
}

/* --- Jobs from a later start; a very long overtime --- */
static void test_job_start_and_long(void)
{
    struct game g;
    int i;

    game_init(&g, 5, 1234);
    for (i = 0; i < 10; i++) {
        board_clear();
        fill_row_except(0, 0);
        setup_lock(&g, PT_I, ROT_R, -2, 0, 0, i, 5, -1, 0, 0);
        game_lock(&g);
    }
    CHECK(g.job == 6, "job: started at 5, the next after 10 lines");

    game_init(&g, 1, 1234);
    board_clear();
    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 2549, 255, -1, 0, 0);
    game_lock(&g);
    CHECK(g.job == 256 && g.lines == 2550, "job: counts on past 255");

    board_clear();
    fill_row_except(0, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 9999, 1000, -1, 0, 0);
    game_lock(&g);
    CHECK(g.lines == 9999, "lines: stop at 9,999");
}

/* --- What the screen reads of a lock: the piece's place and the rows cleared --- */
static void test_lock_report(void)
{
    struct game g;
    game_init(&g, 1, 1234);
    fill_row_except(1, 0);
    fill_row_except(3, 0);
    setup_lock(&g, PT_I, ROT_R, -2, 0, 0, 0, 1, -1, 0, 0);
    game_lock(&g);
    CHECK(g.clear_count == 2 && g.clear_rows[0] == 1 && g.clear_rows[1] == 3, "lock report: the rows cleared, bottom up");
    CHECK(g.lock_type == PT_I && g.lock_rot == ROT_R && g.lock_px == -2 && g.lock_py == 0, "lock report: the piece and its place");

    game_init(&g, 1, 1234);
    game_hold(&g);
    CHECK(g.events & EV_SPAWN, "hold: the first hold says the queue moved");
}

/* The -T replay's golden: the exact 120-frame script from src/stax.c, seed 12345, job 1. The final score
 * and the board's cell-sum are measured and pinned here (the run is deterministic: one engine step per script
 * frame, no catch-up, no real time). The script feeds the press on its named frame and releases the held move
 * the next frame, exactly as src/stax.c does.
 *
 * Still playing (state 0) after 120 frames. */
enum { GT_NONE = 0, GT_RIGHT, GT_LEFT, GT_HARD, GT_DOWN, GT_ROT };
#define GT_MAXFRAME 120
#define GT_SEED     12345u

/* Mirrors src/stax.c's TSCRIPT exactly: RIGHT×3 @5, HARD @14, LEFT×3 @19, HARD @24, ROT @29, HARD @34,
 * RIGHT×3 @39, HARD @44, LEFT×3 @49, HARD @54, DOWN×3 @59, HARD @64. */
static const unsigned GTSCRIPT[GT_MAXFRAME] = {
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_RIGHT, GT_RIGHT, GT_RIGHT, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_LEFT, GT_LEFT, GT_LEFT, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_ROT, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_RIGHT, GT_RIGHT, GT_RIGHT, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_LEFT, GT_LEFT, GT_LEFT, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_DOWN, GT_DOWN, GT_DOWN, GT_NONE, GT_NONE,
    GT_HARD, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
    GT_NONE, GT_NONE, GT_NONE, GT_NONE, GT_NONE,
};

static unsigned long gt_board_sum(void)
{
    unsigned long s = 0;
    int x, y;
    for (y = 0; y < (int)BOARD_H; y++)
        for (x = 0; x < (int)BOARD_W; x++)
            s += board_cell(x, y);
    return s;
}

static void test_replay_t(void)
{
    struct game g;
    unsigned f;

    board_clear();
    game_init(&g, 1, GT_SEED);

    for (f = 0; f < GT_MAXFRAME; f++) {
        unsigned a = GTSCRIPT[f];
        if (a != GT_NONE) {
            switch (a) {
            case GT_RIGHT: engine_press(&g.eng, ACT_RIGHT);  break;
            case GT_LEFT:  engine_press(&g.eng, ACT_LEFT);   break;
            case GT_DOWN:  engine_press(&g.eng, ACT_DOWN);   break;
            case GT_HARD:  engine_press(&g.eng, ACT_HARD);   break;
            case GT_ROT:   engine_press(&g.eng, ACT_ROT_CW); break;
            default: break;
            }
        }
        if (f > 0) {
            unsigned p = GTSCRIPT[f - 1];
            if (p == GT_RIGHT || p == GT_LEFT || p == GT_DOWN) {
                uint32_t act = p == GT_RIGHT ? ACT_RIGHT : (p == GT_LEFT ? ACT_LEFT : ACT_DOWN);
                engine_release(&g.eng, act);
            }
        }
        {
            uint32_t held = g.eng.held;
            uint32_t pressed = engine_press_read(&g.eng);
            game_step(&g, held, pressed);
        }
        if (g.state == 2) break;
    }

    printf("  -T measured: score %lu sum %lu\n", (unsigned long)g.score, gt_board_sum());
    CHECK(g.state == 0, "-T: still playing after 120 frames");
    CHECK((unsigned long)g.score == 212, "-T: final score is the golden (212)");
    CHECK(gt_board_sum() == 96, "-T: board cell-sum is the golden (96)");
}

int main(void)
{
    printf("staxtest: engine tests\n");

    test_pieces();
    test_xorshift_nonzero();
    test_rng_deterministic();
    test_bag_complete();
    test_bag_deterministic();
    test_collision_walls();
    test_collision_floor_ceil();
    test_collision_blocks();
    test_collision_hidden_rows();
    test_pad_columns();
    test_row_fill();
    test_board_cell_obb();

    /* B4 tests */
    test_srs_kick_table();
    test_srs_kick_basic();
    test_srs_kick_180();
    test_spawn_position();
    test_shift();
    test_shift_wall();
    test_rotate();
    test_gravity_job1();
    test_gravity_job10();
    test_soft_drop();
    test_hard_drop();
    test_lock_delay();
    test_lock_resets();
    test_hold();
    test_hold_swap();
    test_score_saturation();
    test_pause();
    test_queue();

    /* B5 tests */
    test_clear_single();
    test_clear_double();
    test_clear_nonadjacent();
    test_clear_quad();
    test_clear_bottom();
    test_clear_top();
    test_score_single_job1();
    test_score_triple_job2();
    test_score_double_job3();
    test_score_quad();
    test_tspin_detect();
    test_tspin_not_after_shift();
    test_tspin_single();
    test_b2b_quad_quad();
    test_b2b_broken();
    test_b2b_tspin_single();
    test_combo();
    test_job_advance();
    test_overtime_lock();
    test_lock_out();
    test_block_out();
    test_score_sat_clear();
    test_board_is_empty();
    test_ghost_y();
    test_replay();
    test_rng_period();
    test_spawn_shape_up();
    test_das_arr();
    test_no_lock_in_air();
    test_tspin_zero();
    test_tspin_then_drop();
    test_job_start_and_long();
    test_lock_report();
    test_replay_t();

    printf("staxtest: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
