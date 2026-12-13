/* board.c: the playfield — 10x40 cells, row fill counts, collision, placement,
 * and line clears.
 *
 * The board is 640 bytes: 40 rows x 16-byte stride (10 used + 6 pad). index = y * 16 + x. y 0 at the bottom,
 * increasing up. 0 empty, 1-7 the piece type. The pad columns 10-15 are never written.
 *
 * MIT licence: see TRADEMARKS.md. */
#include "stax.h"

static unsigned char board[BOARD_SIZE];
static unsigned char row_fill[BOARD_H];

void board_clear(void)
{
    unsigned i;
    for (i = 0; i < BOARD_SIZE; i++) board[i] = 0;
    for (i = 0; i < BOARD_H; i++) row_fill[i] = 0;
}

/* The cell at (x, y): 0 empty or 1-7 the piece type. Out of bounds (x >= 10, y >= 40, y < 0) is occupied. */
unsigned char board_cell(int x, int y)
{
    if (x < 0 || x >= (int)BOARD_W || y < 0 || y >= (int)BOARD_H) return 1;
    return board[y * BOARD_STRIDE + x];
}

/* 1 if a piece of type/rot at box position (x, y) collides with a wall, the floor, or a locked cell.
 * (x, y) is the box origin in board coordinates: the cell at box offset (dx, dy) is at board (x+dx, y+dy). */
int board_collides(int type, int rot, int x, int y)
{
    int i;
    for (i = 0; i < 4; i++) {
        int cx = x + SHAPES[type][rot][i].dx;
        int cy = y + SHAPES[type][rot][i].dy;
        if (cx < 0 || cx >= (int)BOARD_W || cy < 0 || cy >= (int)BOARD_H) return 1;
        if (board[cy * BOARD_STRIDE + cx] != 0) return 1;
    }
    return 0;
}

/* Write a piece's 4 cells into the board and update the fill counts. */
void board_place(int type, int rot, int x, int y)
{
    int i;
    for (i = 0; i < 4; i++) {
        int cx = x + SHAPES[type][rot][i].dx;
        int cy = y + SHAPES[type][rot][i].dy;
        board[cy * BOARD_STRIDE + cx] = (unsigned char)type;
        row_fill[cy]++;
    }
}

/* The number of filled cells in row y (0-39). */
unsigned char board_row_fill(int y)
{
    if (y < 0 || y >= (int)BOARD_H) return 0;
    return row_fill[y];
}

/* 1 if row y is full (10 cells). */
int board_row_full(int y)
{
    return row_fill[y] >= 10;
}

/* The raw board byte at row y, column x (0-15, including the pad). For tests only. */
unsigned char board_raw(int x, int y)
{
    return board[y * BOARD_STRIDE + x];
}

/* B5: clear the given full rows and shift rows above downward.
 * rows[] must be sorted descending (top to bottom) so that clearing a higher
 * row first doesn't shift a lower target row out of position.
 * Removing row y: rows y+1..H-1 drop by 1. row[j] = row[j+1] for j = y..H-2
 * (bottom to top to avoid overwriting), new top row is empty. */
int board_clear_lines(int *rows, int count)
{
    int r, i, x;
    for (r = 0; r < count; r++) {
        int y = rows[r];
        /* rows above y fall down by 1: row[j] = row[j+1], bottom to top */
        for (i = y; i < (int)BOARD_H - 1; i++) {
            for (x = 0; x < (int)BOARD_W; x++) {
                board[i * BOARD_STRIDE + x] = board[(i + 1) * BOARD_STRIDE + x];
            }
            row_fill[i] = row_fill[i + 1];
        }
        /* new top row is empty */
        for (x = 0; x < (int)BOARD_W; x++) {
            board[((int)BOARD_H - 1) * BOARD_STRIDE + x] = 0;
        }
        row_fill[(int)BOARD_H - 1] = 0;
    }
    return count;
}

/* B5: 1 if the board is completely empty. */
int board_is_empty(void)
{
    int y;
    for (y = 0; y < (int)BOARD_H; y++) {
        if (row_fill[y] > 0) return 0;
    }
    return 1;
}

/* Test helper: set a single cell directly (bypasses piece shapes). */
void board_set_cell(int x, int y, unsigned char type)
{
    if (x < 0 || x >= (int)BOARD_W || y < 0 || y >= (int)BOARD_H) return;
    if (board[y * BOARD_STRIDE + x] == 0) {
        row_fill[y]++;
    }
    board[y * BOARD_STRIDE + x] = type;
}
