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

static int passed, failed;

#define CHECK(cond, msg) do { \
    if (cond) { passed++; printf("PASS: %s\n", msg); } \
    else      { failed++; printf("FAIL: %s\n", msg); } \
} while (0)

/* --- Pieces: each of 7x4 rotations has exactly 4 cells in the box --- */
static void test_pieces(void)
{
    int p, r, i, j;
    for (p = 1; p < PT_N; p++) {
        for (r = 0; r < ROT_N; r++) {
            int count = 0;
            int in_box = 1;
            int all_distinct = 1;
            for (i = 0; i < 4; i++) {
                int dx = SHAPES[p][r][i].dx;
                int dy = SHAPES[p][r][i].dy;
                if (dx < 0 || dx >= (int)BOX[p] || dy < 0 || dy >= (int)BOX[p]) in_box = 0;
                for (j = i + 1; j < 4; j++) {
                    if (SHAPES[p][r][i].dx == SHAPES[p][r][j].dx &&
                        SHAPES[p][r][i].dy == SHAPES[p][r][j].dy) all_distinct = 0;
                }
            }
            count = 4; /* always 4 cells by definition */
            {
                char msg[128];
                snprintf(msg, sizeof msg, "piece %d rot %d: 4 cells, in box, distinct", p, r);
                CHECK(count == 4 && in_box && all_distinct, msg);
            }
        }
    }
}

/* --- Spawn orientations: check specific cells for each piece's rotation 0 --- */
static void test_spawn_orientations(void)
{
    /* I: flat horizontal, row 1 of 4x4: (0,1)(1,1)(2,1)(3,1) */
    CHECK(SHAPES[PT_I][ROT_0][0].dx==0 && SHAPES[PT_I][ROT_0][0].dy==1 &&
          SHAPES[PT_I][ROT_0][1].dx==1 && SHAPES[PT_I][ROT_0][1].dy==1 &&
          SHAPES[PT_I][ROT_0][2].dx==2 && SHAPES[PT_I][ROT_0][2].dy==1 &&
          SHAPES[PT_I][ROT_0][3].dx==3 && SHAPES[PT_I][ROT_0][3].dy==1,
          "I spawn: flat horizontal row 1");

    /* O: 2x2 at (1,0)(2,0)(1,1)(2,1) */
    CHECK(SHAPES[PT_O][ROT_0][0].dx==1 && SHAPES[PT_O][ROT_0][0].dy==0 &&
          SHAPES[PT_O][ROT_0][1].dx==2 && SHAPES[PT_O][ROT_0][1].dy==0 &&
          SHAPES[PT_O][ROT_0][2].dx==1 && SHAPES[PT_O][ROT_0][2].dy==1 &&
          SHAPES[PT_O][ROT_0][3].dx==2 && SHAPES[PT_O][ROT_0][3].dy==1,
          "O spawn: 2x2");

    /* T: point up: (1,0)(0,1)(1,1)(2,1) */
    CHECK(SHAPES[PT_T][ROT_0][0].dx==1 && SHAPES[PT_T][ROT_0][0].dy==0 &&
          SHAPES[PT_T][ROT_0][1].dx==0 && SHAPES[PT_T][ROT_0][1].dy==1 &&
          SHAPES[PT_T][ROT_0][2].dx==1 && SHAPES[PT_T][ROT_0][2].dy==1 &&
          SHAPES[PT_T][ROT_0][3].dx==2 && SHAPES[PT_T][ROT_0][3].dy==1,
          "T spawn: point up");

    /* J: nub top-left: (0,0)(0,1)(1,1)(2,1) */
    CHECK(SHAPES[PT_J][ROT_0][0].dx==0 && SHAPES[PT_J][ROT_0][0].dy==0 &&
          SHAPES[PT_J][ROT_0][1].dx==0 && SHAPES[PT_J][ROT_0][1].dy==1 &&
          SHAPES[PT_J][ROT_0][2].dx==1 && SHAPES[PT_J][ROT_0][2].dy==1 &&
          SHAPES[PT_J][ROT_0][3].dx==2 && SHAPES[PT_J][ROT_0][3].dy==1,
          "J spawn: nub top-left");

    /* L: nub top-right: (2,0)(0,1)(1,1)(2,1) */
    CHECK(SHAPES[PT_L][ROT_0][0].dx==2 && SHAPES[PT_L][ROT_0][0].dy==0 &&
          SHAPES[PT_L][ROT_0][1].dx==0 && SHAPES[PT_L][ROT_0][1].dy==1 &&
          SHAPES[PT_L][ROT_0][2].dx==1 && SHAPES[PT_L][ROT_0][2].dy==1 &&
          SHAPES[PT_L][ROT_0][3].dx==2 && SHAPES[PT_L][ROT_0][3].dy==1,
          "L spawn: nub top-right");

    /* S: flat: (1,0)(2,0)(0,1)(1,1) */
    CHECK(SHAPES[PT_S][ROT_0][0].dx==1 && SHAPES[PT_S][ROT_0][0].dy==0 &&
          SHAPES[PT_S][ROT_0][1].dx==2 && SHAPES[PT_S][ROT_0][1].dy==0 &&
          SHAPES[PT_S][ROT_0][2].dx==0 && SHAPES[PT_S][ROT_0][2].dy==1 &&
          SHAPES[PT_S][ROT_0][3].dx==1 && SHAPES[PT_S][ROT_0][3].dy==1,
          "S spawn: flat");

    /* Z: flat: (0,0)(1,0)(1,1)(2,1) */
    CHECK(SHAPES[PT_Z][ROT_0][0].dx==0 && SHAPES[PT_Z][ROT_0][0].dy==0 &&
          SHAPES[PT_Z][ROT_0][1].dx==1 && SHAPES[PT_Z][ROT_0][1].dy==0 &&
          SHAPES[PT_Z][ROT_0][2].dx==1 && SHAPES[PT_Z][ROT_0][2].dy==1 &&
          SHAPES[PT_Z][ROT_0][3].dx==2 && SHAPES[PT_Z][ROT_0][3].dy==1,
          "Z spawn: flat");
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

    /* I piece at y=-1: cells at dy=1 -> cy=0, in bounds. y=-2: cy=-1, out */
    CHECK(board_collides(PT_I, ROT_0, 0, -2) == 1, "collision: I at y=-2 hits floor");

    /* I piece at y=0: cells at dy=1 -> cy=1, in bounds. Should NOT collide. */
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

    /* T at y=38: cells at dy=1 -> cy=39, in bounds. Should NOT collide. */
    CHECK(board_collides(PT_T, ROT_0, 0, 38) == 0, "no collision: T at y=38 fits");

    /* T at y=39: cells at dy=1 -> cy=40, out of bounds */
    CHECK(board_collides(PT_T, ROT_0, 0, 39) == 1, "collision: T at y=39 hits ceiling");

    /* I at y=39: cells at dy=1 -> cy=40, out */
    CHECK(board_collides(PT_I, ROT_0, 0, 39) == 1, "collision: I at y=39 hits ceiling");

    /* I at y=38: cells at dy=1 -> cy=39, in bounds */
    CHECK(board_collides(PT_I, ROT_0, 0, 38) == 0, "no collision: I at y=38 fits");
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
    CHECK(board_cell(1, 26) == PT_I, "board: I placed in hidden row at correct cell");
}

/* --- Collision: pad columns are never written --- */
static void test_pad_columns(void)
{
    board_clear();

    /* Place an I at x=6 (rightmost cell at cx=9). Pad columns 10-15 should be 0. */
    board_place(PT_I, ROT_0, 6, 0);
    {
        int i, ok = 1;
        for (i = 10; i < 16; i++) {
            if (board_raw(i, 0) != 0) { ok = 0; break; }
        }
        CHECK(ok, "pad columns 10-15: never written after I at x=6");
    }

    /* Place a T at x=7 (rightmost cell at cx=9). Pad columns should be 0. */
    board_clear();
    board_place(PT_T, ROT_0, 7, 0);
    {
        int i, ok = 1;
        for (i = 10; i < 16; i++) {
            if (board_raw(i, 0) != 0) { ok = 0; break; }
        }
        CHECK(ok, "pad columns 10-15: never written after T at x=7");
    }
}

/* --- Board: row fill counts --- */
static void test_row_fill(void)
{
    board_clear();

    CHECK(board_row_fill(0) == 0, "row fill: empty board row 0 is 0");

    /* Place an I at (0, 0): fills row 1 (cells at dy=1). Row 0 stays 0. */
    board_place(PT_I, ROT_0, 0, 0);
    CHECK(board_row_fill(1) == 4, "row fill: I at y=0 fills row 1 to 4");
    CHECK(board_row_fill(0) == 0, "row fill: I at y=0 does not fill row 0");

    /* Place another I at (0, 1): cells at dy=1 -> row 2. */
    board_place(PT_I, ROT_0, 0, 1);
    CHECK(board_row_fill(2) == 4, "row fill: I at y=1 fills row 2 to 4");

    /* Fill row 0 completely: place I at (0,-1)? No, y must be >= 0.
     * Instead, place 4 I pieces at different x to fill row 1. */
    board_clear();
    board_place(PT_I, ROT_0, 0, 0);  /* row 1: cols 0-3 */
    board_place(PT_I, ROT_0, 4, 0);  /* row 1: cols 4-7 */
    CHECK(board_row_fill(1) == 8, "row fill: two I's fill row 1 to 8");
    CHECK(board_row_full(1) == 0, "row full: 8 is not full");

    /* Fill the remaining 2: place O at (8, 0)? O cells at (9,0)(10,0)(9,1)(10,1) — x=10 is out of bounds.
     * Place O at (7, 0): cells at (8,0)(9,0)(8,1)(9,1). Row 0: cols 8,9. Row 1: cols 8,9. */
    board_place(PT_O, ROT_0, 7, 0);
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

int main(void)
{
    printf("staxtest: engine tests\n");

    test_pieces();
    test_spawn_orientations();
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

    printf("staxtest: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
