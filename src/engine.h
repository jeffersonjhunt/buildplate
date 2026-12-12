/* engine.h: STAX's frame and input state, in plain C, testable without the card.
 *
 * The held-action and pressed-action masks, DAS (delayed auto-shift) and ARR (auto-repeat rate) for the held move
 * and soft keys, and the frame counter. No OODOS calls here: the clock is passed in as each tick's elapsed
 * milliseconds (the game computes it from tm_ms; the tests pass a fake), so the masks and the repeat can be driven
 * without the emulator (docs/B1-plan.md, question 4). B3's engine.test reuses this.
 *
 * The actions and their bits are the set agreed in docs/B1-plan.md (question 1); the key that makes each, and its
 * HID usage, are in input.c. */
#ifndef STAX_ENGINE_H
#define STAX_ENGINE_H

#include <stdint.h>

/* The actions, one bit each (docs/B1-plan.md's table). */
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
};

/* DAS and ARR, in milliseconds (docs/B1-plan.md, question 3): how long a key is held before it first repeats, and
 * how often it repeats after. Conventional values, tunable here. FRAME_MS is the clamp: a frame that ran longer
 * than a vsync is capped to one frame's time so its repeats do not burst. */
#define DAS_MS   170u
#define ARR_MS   40u
#define FRAME_MS 16u

/* The actions that repeat while held: the left, right and down moves. Rotation, hard drop, hold, pause and quit act
 * once on the press and do not repeat. */
#define ACT_REPEAT (ACT_LEFT | ACT_RIGHT | ACT_DOWN)

/* engine.c keeps one of these; the tests make their own. */
struct engine {
    uint32_t held;              /* the actions currently held, a bit each */
    uint32_t pressed;           /* the actions pressed this frame, cleared by engine_press_read */
    uint32_t frame;             /* the frame count, bumped by engine_tick */
    uint16_t das[3];            /* per repeating action: ms held since the press, 0 when not held */
    uint16_t arr[3];            /* per repeating action: ms since the last repeat, DAS_MS when not repeating */
    int      rep[3];            /* per repeating action: 1 once DAS is served and it is repeating */
};

void engine_init(struct engine *e);                 /* zero it */
void engine_press(struct engine *e, uint32_t act);  /* a key went down: set held, set pressed, arm the repeat */
void engine_release(struct engine *e, uint32_t act); /* a key went up: clear held, stop the repeat */
uint32_t engine_press_read(struct engine *e);       /* the pressed mask for this frame, cleared */
void engine_tick(struct engine *e, uint32_t ms);    /* advance DAS/ARR by ms (clamped), bump the frame */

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

#endif
