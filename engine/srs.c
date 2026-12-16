/* engine/srs.c: the SRS (Super Rotation System) kick tables.
 *
 * Two tables: JLSTZ (pieces J, L, S, T, Z) and I (the I-piece). Each table has an entry for every
 * rotation transition (0→R, R→2, 2→L, L→0, R→0, 0→L, L→2, 2→R), and 5 kick offsets per entry.
 * The O-piece does not rotate (or rotates in place with no kicks). 180° rotation uses no kicks.
 *
 * Coordinates: positive dx is right, positive dy is up (board coordinates, y increases upward).
 * The tables are the standard SRS data.
 *
 * The table is a flat array: index = ((from * 4 + to) * 5 + k), k 0-4.
 * Only the 8 valid transitions (0→R, 0→L, R→0, R→2, 2→R, 2→L, L→0, L→2) are used;
 * the other 8 combinations are zeroed (no kicks).
 *
 * MIT licence: see TRADEMARKS.md.
 */
#include "engine.h"

/* 16 transitions × 5 kicks = 80 entries. Index = from*4+to. Only the 8 valid
 * rotation transitions are non-zero: 0→R(1), 0→L(3), R→0(4), R→2(6), 2→R(9), 2→L(11), L→0(12), L→2(14). */
const struct kick KICK_JLSTZ[16][5] = {
    /* 0 (0→0, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 1 (0→R) */          { {0,0}, {-1,0}, {-1,1}, {0,-2}, {-1,-2} },
    /* 2 (0→2, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 3 (0→L) */          { {0,0}, {1,0}, {1,1}, {0,-2}, {1,-2} },
    /* 4 (R→0) */          { {0,0}, {1,0}, {1,-1}, {0,2}, {1,2} },
    /* 5 (R→R, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 6 (R→2) */          { {0,0}, {1,0}, {1,-1}, {0,2}, {1,2} },
    /* 7 (R→L, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 8 (2→0, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 9 (2→R) */          { {0,0}, {-1,0}, {-1,1}, {0,-2}, {-1,-2} },
    /* 10 (2→2, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 11 (2→L) */         { {0,0}, {1,0}, {1,1}, {0,-2}, {1,-2} },
    /* 12 (L→0) */         { {0,0}, {-1,0}, {-1,-1}, {0,2}, {-1,2} },
    /* 13 (L→R, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 14 (L→2) */         { {0,0}, {-1,0}, {-1,-1}, {0,2}, {-1,2} },
    /* 15 (L→L, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
};

/* The I-piece kick table, same flat layout (index = from*4+to). */
const struct kick KICK_I[16][5] = {
    /* 0 (0→0, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 1 (0→R) */          { {0,0}, {-2,0}, {1,0}, {-2,-1}, {1,2} },
    /* 2 (0→2, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 3 (0→L) */          { {0,0}, {-1,0}, {2,0}, {-1,2}, {2,-1} },
    /* 4 (R→0) */          { {0,0}, {2,0}, {-1,0}, {2,1}, {-1,-2} },
    /* 5 (R→R, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 6 (R→2) */          { {0,0}, {-1,0}, {2,0}, {-1,2}, {2,-1} },
    /* 7 (R→L, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 8 (2→0, unused) */  { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 9 (2→R) */          { {0,0}, {1,0}, {-2,0}, {1,-2}, {-2,1} },
    /* 10 (2→2, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 11 (2→L) */         { {0,0}, {2,0}, {-1,0}, {2,1}, {-1,-2} },
    /* 12 (L→0) */         { {0,0}, {1,0}, {-2,0}, {1,-2}, {-2,1} },
    /* 13 (L→R, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
    /* 14 (L→2) */         { {0,0}, {-2,0}, {1,0}, {-2,-1}, {1,2} },
    /* 15 (L→L, unused) */ { {0,0},{0,0},{0,0},{0,0},{0,0} },
};

/* srs_kick: try the 5 kick offsets for a rotation transition.
 * Returns the index of the first kick that fits (0-4), or -1 if none fit.
 * type: piece type (1-7). from/to: rotation states (0-3).
 * x, y: the piece's current box position. The kick is applied on top. */
int srs_kick(int type, int from, int to, int x, int y)
{
    const struct kick (*table)[5];
    int i;

    if (type == PT_O) {
        return board_collides(type, to, x, y) ? -1 : 0;
    }

    if (type == PT_I)
        table = &KICK_I[(from * 4 + to)];
    else
        table = &KICK_JLSTZ[(from * 4 + to)];

    for (i = 0; i < 5; i++) {
        if (!board_collides(type, to, x + (*table)[i].dx, y + (*table)[i].dy))
            return i;
    }
    return -1;
}

/* srs_kick_180: 180° rotation uses no kicks, just a fit test.
 * Returns 0 if the piece fits at the 180° rotation, -1 otherwise. */
int srs_kick_180(int type, int from, int x, int y)
{
    int to = (from + 2) & 3;
    return board_collides(type, to, x, y) ? -1 : 0;
}
