/* draw.h: the play screen — the frame's drawing (locked cells, HUD, HOLD, NEXT, the callout, the
 * line-clear flash, the well's row shift, pause, game over) and the piece/ghost sprites.
 *
 * The screen (surfaces, the draw list, the flip, the sprite entries) is screen.c; this is the game's
 * picture on top of it. MIT licence: see TRADEMARKS.md. */
#ifndef STAX_DRAW_H
#define STAX_DRAW_H

#include "engine.h"
#include "screen.h"

/* A VOP_FILL through the draw list, to the back buffer (x, y, w, h, colour). */
unsigned draw_fill(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h, unsigned px);

/* Draw the play screen's static parts once, at the start of a game: the backdrop fill, the header, the
 * HOLD, SHIFT and NEXT panels, the well (frame, sliver, grid dots) and the footer. */
unsigned draw_chrome(struct screen *s);

/* Draw the piece and its ghost as sprites 0-7 for the current frame. A hidden sprite (no piece, or hidden)
 * is depth 0. */
void draw_sprites(struct screen *s, const struct game *g, int ghost_y);

/* The well's bitmap (the 20 visible rows' pixels, a 160x320 RGB444 surface): the locked cells' textures,
 * updated only when the well changes, and blitted to the back in one 160x320 copy per frame (draw_frame). */
unsigned well_reset(struct screen *s);     /* all-empty (20 copies of the empty well row) */
unsigned well_rebuild(struct screen *s);   /* every cell from the board (200 copies); call on a lock */

/* The well's blit: one 160x320 copy of the well's bitmap to the back. In every frame's list, so the flip's
 * replay keeps both buffers' well pixels current. */
unsigned draw_well(struct screen *s);

/* The frame's dynamic parts, drawn only when `events` says they changed: the HUD and NEXT on a lock (the
 * score, the lines and the queue shift), and HOLD on a hold. The well's blit is separate (draw_well). */
unsigned draw_frame(struct screen *s, struct game *g, uint32_t events);

/* The whole frame at once — the chrome, the well, the HUD, HOLD and NEXT — for the game's first frame and the
 * resume from a pause, when the back needs the picture rebuilt. After the flip's replay the two buffers carry
 * it, so a later frame draws only what changed (draw_well, draw_frame). */
unsigned draw_frame_full(struct screen *s, struct game *g);

/* The line-clear flash: fill the given well rows (board y, bottom-up) with the flash cell. */
unsigned draw_flash(struct screen *s, const int *rows, int count);

/* The well's row shift: copy the well above the cleared rows down by 16*count pixels, then the empty-row
 * strip into the top `count` rows. rows must be the cleared rows (board y, bottom-up). */
unsigned draw_row_shift(struct screen *s, const int *rows, int count);

/* Pause: blank the well (empty rows), clear HOLD and NEXT. The sprites are hidden by the loop. */
unsigned draw_pause(struct screen *s);

/* Game over: the greyed row (board y) of the well, one row of grey cells. */
unsigned draw_over_row(struct screen *s, int row);

/* The LINE STOP box (212,148)-(427,340) with OUTPUT, JOB, LAYERS. */
unsigned draw_line_stop(struct screen *s, const struct game *g);

/* The callout box (32,384)-(207,431) with the given action text. */
unsigned draw_callout(struct screen *s, const char *text);

#endif
