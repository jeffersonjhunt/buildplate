/* engine.c: the input masks, in plain C.
 *
 * input.c (or a test) reports each key's down and up; the main loop reads held and takes pressed once a frame. A key
 * pressed and released within one frame is still in pressed, so a tap is never lost. The left/right auto-repeat is
 * the game's, counted in frames (engine/game.c).
 *
 * C89 (cc65): declarations at the top of each block. MIT licence: see TRADEMARKS.md. */
#include "engine.h"

void engine_init(struct engine *e)
{
    e->held = 0;
    e->pressed = 0;
}

void engine_press(struct engine *e, uint32_t act)
{
    e->held |= act;
    e->pressed |= act;
}

void engine_release(struct engine *e, uint32_t act)
{
    e->held &= ~act;
}

uint32_t engine_press_read(struct engine *e)
{
    uint32_t p = e->pressed;
    e->pressed = 0;
    return p;
}
