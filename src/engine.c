/* engine.c: the frame and input state, in plain C.
 *
 * The held and pressed masks, DAS and ARR for the held move and soft keys, and the frame counter. This file makes no
 * OODOS call: each tick's elapsed time is passed in (the game computes it from tm_ms; the tests pass a fake), so
 * B3's engine.test can drive it without the emulator. A frame that ran longer than a vsync is clamped to FRAME_MS,
 * so the held keys do not burst into a run of repeats on the next tick (the "tm_ms catch-up" in PLAN.md's B1).
 *
 * The repeating actions are the left, right and down moves (ACT_REPEAT). Rotation, hard drop, hold, pause and quit
 * act once on the press and never repeat: they are set in pressed on the down and never re-added by a tick.
 *
 * C89 (cc65): declarations at the top of each block. MIT licence: see TRADEMARKS.md. */
#include "engine.h"

/* The repeating actions, in the order of das/arr/rep's slots. */
static const uint32_t rep_act[3] = { ACT_LEFT, ACT_RIGHT, ACT_DOWN };

void engine_init(struct engine *e)
{
    int i;
    e->held = 0;
    e->pressed = 0;
    e->frame = 0;
    for (i = 0; i < 3; i++) {
        e->das[i] = 0;
        e->arr[i] = DAS_MS;
        e->rep[i] = 0;
    }
}

/* Arm the repeat for the actions that repeat: a fresh press starts the DAS clock and the ARR clock. */
static void rep_arm(struct engine *e, uint32_t act)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (rep_act[i] & act) {
            e->das[i] = 0;
            e->arr[i] = 0;
            e->rep[i] = 0;
        }
    }
}

void engine_press(struct engine *e, uint32_t act)
{
    e->held |= act;
    e->pressed |= act;
    rep_arm(e, act & ACT_REPEAT);
}

void engine_release(struct engine *e, uint32_t act)
{
    int i;
    e->held &= ~act;
    for (i = 0; i < 3; i++) {
        if (rep_act[i] & act) {
            e->das[i] = 0;
            e->arr[i] = DAS_MS;
            e->rep[i] = 0;
        }
    }
}

uint32_t engine_press_read(struct engine *e)
{
    uint32_t p = e->pressed;
    e->pressed = 0;
    return p;
}

void engine_tick(struct engine *e, uint32_t ms)
{
    int i;
    uint32_t a;
    /* The catch-up: a frame that ran long is clamped to one frame's time, so its repeats do not burst. */
    if (ms > FRAME_MS) ms = FRAME_MS;
    e->frame++;
    for (i = 0; i < 3; i++) {
        a = rep_act[i];
        if (!(e->held & a)) continue;
        e->das[i] = (uint16_t)(e->das[i] + ms);
        if (!e->rep[i]) {
            if (e->das[i] >= DAS_MS) e->rep[i] = 1;
            /* The first ARR tick begins on the tick after DAS latches, so the first repeat is one full ARR period
             * after DAS is served (~DAS_MS + ARR_MS after the press), not DAS_MS alone. */
        } else {
            e->arr[i] = (uint16_t)(e->arr[i] + ms);
            while (e->arr[i] >= ARR_MS) {
                e->arr[i] = (uint16_t)(e->arr[i] - ARR_MS);
                e->pressed |= a;
            }
        }
    }
}
