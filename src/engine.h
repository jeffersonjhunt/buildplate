/* engine.h: STAX's input masks and its game engine, in plain C, testable without the card.
 *
 * No OODOS calls and no milliseconds here: the main loop turns time into frames and calls game_step once a frame.
 * The key that makes each action is in input.c. */
#ifndef STAX_ENGINE_H
#define STAX_ENGINE_H

#include <stdint.h>

/* The actions, one bit each. */
enum {
    ACT_LEFT     = 1u << 0,
    ACT_RIGHT    = 1u << 1,
    ACT_DOWN     = 1u << 2,
    ACT_ROT_CW   = 1u << 3,
    ACT_ROT_CCW  = 1u << 4,
    ACT_HARD     = 1u << 5,
    ACT_HOLD     = 1u << 6,
    ACT_PAUSE    = 1u << 7,
    ACT_QUIT     = 1u << 8,
    ACT_ROT_180  = 1u << 9,
    ACT_RESTART  = 1u << 10,
    ACT_ANY      = 1u << 11,   /* pressed only: some key went down, whether or not the game uses it */
};

/* The input masks: what is held, and what was pressed since the last read. */
struct engine {
    uint32_t held;
    uint32_t pressed;
};

void engine_init(struct engine *e);                 /* zero it */
void engine_press(struct engine *e, uint32_t act);  /* a key went down: set held and pressed */
void engine_release(struct engine *e, uint32_t act); /* a key went up: clear held (pressed stays, so a tap counts) */
uint32_t engine_press_read(struct engine *e);       /* the pressed mask, cleared */

/* B3: the engine core — pieces, board, RNG, collision. No OODOS calls; testable in plain C.
 * See stax.h for the constants (board dimensions, piece types, rotations, struct cell, SHAPES, BOX). */
#include "stax.h"

/* engine/rng.c */
unsigned short xorshift16(unsigned short *state);
void           bag_init(unsigned short *rng, unsigned char *bag);
unsigned char  bag_next(unsigned short *rng, unsigned char *bag, int *bag_left);

/* engine/board.c */
void          board_clear(void);
unsigned char board_cell(int x, int y);
int           board_collides(int type, int rot, int x, int y);
void          board_place(int type, int rot, int x, int y);
unsigned char board_row_fill(int y);
int           board_row_full(int y);
unsigned char board_raw(int x, int y);     /* raw byte including pad; for tests */
int           board_clear_lines(int *rows, int count);  /* B5 */
int           board_is_empty(void);                         /* B5 */
void          board_set_cell(int x, int y, unsigned char t); /* test helper */

/* B4: SRS rotation (engine/srs.c) */
int           srs_kick(int type, int from, int to, int x, int y);
int           srs_kick_180(int type, int from, int x, int y);

/* B4: the game state. Embeds the B1 engine (frame/input). */
struct game {
    struct engine    eng;
    unsigned char    type;        /* 1-7 */
    unsigned char    rot;         /* 0-3 */
    signed char      px, py;      /* box bottom-left on the board */
    uint32_t         grav_acc;    /* gravity accumulator, 16.16 fixed-point */
    unsigned short   job;         /* 1-10, keeps counting in overtime */
    unsigned char    start_job;   /* the job the game began at: the next job is every 10 lines from there */
    unsigned char    lock_timer;  /* frames remaining, 0 = not on the ground */
    unsigned char    lock_resets; /* resets used this piece, max 15 */
    signed char      lowest_y;    /* the piece's lowest row so far */
    unsigned char    hold_type;   /* 0 = none, 1-7 */
    unsigned char    hold_used;   /* 1 = hold used this piece */
    unsigned char    queue[5];    /* next 5 pieces */
    unsigned char    bag[7];      /* current 7-bag */
    int              bag_left;
    unsigned short   rng;
    uint32_t         score;
    unsigned short   lines;
    unsigned char    state;       /* 0 = playing, 1 = paused, 2 = over */
    uint32_t         events;      /* event bits set by game_step */
    /* B5: rules */
    unsigned char    last_was_rot;/* 1 if the last successful action was a rotation */
    unsigned char    b2b;         /* 1 if the previous line clear was a "difficult" clear */
    signed char      combo;       /* consecutive line clears, -1 = none */
    unsigned char    lock_frames; /* current lock delay (shrinks in overtime) */
    unsigned char    clear_count; /* lines cleared this lock */
    unsigned char    tspin;       /* 1 if this lock was a T-spin */
    unsigned char    clear_rows[4]; /* the rows this lock cleared, bottom up, numbered as before the clear */
    unsigned char    lock_type, lock_rot; /* the piece this lock wrote, and where: for the screen */
    signed char      lock_px, lock_py;
    signed char      das_dir;     /* the direction auto-repeating: -1, 1, or 0 for none */
    unsigned char    das_count;   /* frames it has been held */
    unsigned char    das, arr;    /* the player's: frames before a held key repeats, and between (0: to the wall) */
};

/* B4: game logic (engine/game.c) */
void          game_init(struct game *g, unsigned char job, unsigned short rng_seed);
void          game_step(struct game *g, uint32_t held, uint32_t pressed);
int           game_shift(struct game *g, int dir);
int           game_rotate(struct game *g, int dir);   /* 1=CW, -1=CCW, 0=180 */
int           game_soft_drop(struct game *g);
void          game_hard_drop(struct game *g);
int           game_hold(struct game *g);
void          game_lock(struct game *g);
int           game_ghost_y(struct game *g);    /* B6: the lowest py the piece reaches by dropping */
unsigned char lock_delay_for(struct game *g);  /* B5 */

#endif
