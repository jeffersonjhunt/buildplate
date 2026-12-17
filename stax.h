/* stax.h: STAX's constants — the board, the pieces, the rotations.
 *
 * MIT licence: see TRADEMARKS.md. */
#ifndef STAX_STAX_H
#define STAX_STAX_H

/* The board: 10 columns, 40 rows (rows 0-19 visible, 20-39 hidden buffer). y 0 at the bottom, increasing up.
 * The stride is 16 (10 used + 6 pad); the pad columns 10-15 are never written. index = y * STRIDE + x. */
#define BOARD_W      10u
#define BOARD_H      40u
#define BOARD_STRIDE 16u
#define BOARD_SIZE   (BOARD_H * BOARD_STRIDE)

/* Piece types, 0 empty, 1-7 the pieces (the board's cell values). */
enum {
    PT_EMPTY = 0,
    PT_I = 1,
    PT_O = 2,
    PT_T = 3,
    PT_S = 4,
    PT_Z = 5,
    PT_J = 6,
    PT_L = 7,
    PT_N = 8,   /* the count, not a piece */
};

/* Rotation states: 0 (spawn), R (clockwise), 2 (180), L (counter-clockwise). */
enum {
    ROT_0 = 0,
    ROT_R = 1,
    ROT_2 = 2,
    ROT_L = 3,
    ROT_N = 4,
};

/* A cell offset within a piece's bounding box. */
struct cell {
    signed char dx;
    signed char dy;
};

/* The seven pieces' shapes: SHAPES[8][4][4] (piece 0 is unused, 1-7 the pieces; 4 rotations; 4 cells). */
extern const struct cell SHAPES[PT_N][ROT_N][4];

/* The box size for each piece: 4 for I and O, 3 for the rest. */
extern const unsigned BOX[PT_N];

/* B4: SRS kick offsets. */
struct kick {
    signed char dx;
    signed char dy;
};

/* The SRS kick tables, flat: index = from*4+to, 5 kicks each. 16 entries (only 8 used). */
extern const struct kick KICK_JLSTZ[16][5];
extern const struct kick KICK_I[16][5];

/* B4: lock delay, in frames (0.5 s at 60 Hz). */
#define LOCK_FRAMES   30u
#define LOCK_MIN_FRAMES 12u
#define LOCK_MAX_RESETS 15u
#define SCORE_MAX     99999999uL

/* B5: lines per job. */
#define LINES_PER_JOB 10u
#define LINES_MAX     9999u

/* Left/right auto-repeat, in frames: the delay before the first repeat, then the time between repeats. The defaults:
 * the player can set both. */
#define DAS_FRAMES    10u
#define ARR_FRAMES    2u

#endif
