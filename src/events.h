/* events.h: the engine's event bits, set by game_step and read by the render (the callout, the flash, the
 * job card). Kept in a header so render/draw.c and src/stax.c can name them without redefining them.
 *
 * MIT licence: see TRADEMARKS.md. */
#ifndef STAX_EVENTS_H
#define STAX_EVENTS_H

enum {
    EV_SHIFT    = 1u << 0,
    EV_ROTATE   = 1u << 1,
    EV_HARD     = 1u << 2,
    EV_LOCK     = 1u << 3,
    EV_HOLD     = 1u << 4,
    EV_CLEAR    = 1u << 5,
    EV_SPAWN    = 1u << 6,
    EV_TSPIN    = 1u << 7,
    EV_B2B      = 1u << 8,
    EV_COMBO    = 1u << 9,
    EV_NEWJOB   = 1u << 10,
    EV_GAMEOVER = 1u << 11,
};

#endif
