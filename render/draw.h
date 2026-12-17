/* draw.h: the play screen — the panels, the well, the HUD, HOLD, NEXT, the callout, game over, and the piece and ghost
 * sprites; and the parts the menus (menu.h) share with it.
 *
 * The screen (surfaces, the draw list, the flip, the sprite entries) is screen.c; this is the game's
 * picture on top of it. MIT licence: see TRADEMARKS.md. */
#ifndef STAX_DRAW_H
#define STAX_DRAW_H

#include "engine.h"
#include "screen.h"

/* The UI's RGB444 colours (the spec's). */
#define C_PANEL   0x111u
#define C_WELL    0x211u
#define C_LINE    0x443u
#define C_LABEL   0x998u
#define C_TEXT    0xEDDu
#define C_ACCENT  0xC50u
#define C_VALUE   0xFA0u
#define C_ALERT   0xF42u
#define C_FLASH   0xFFFu

/* A VOP_FILL through the draw list, to the back buffer (x, y, w, h, colour). */
unsigned draw_fill(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h, unsigned px);

/* The backdrop, there: what uncovers it. */
unsigned draw_backdrop(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h);

/* v as decimal in width digits, zeros in front. buf holds width + 1, and comes back. */
char *digits(char *buf, uint32_t v, int width);

/* A line of text about a middle; the bar of keys at the foot; the header, with the high score; a panel. */
unsigned draw_centred(struct screen *s, unsigned mid, unsigned y, unsigned fg, const char *str);
unsigned draw_footer(struct screen *s, const char *keys);
unsigned draw_header(struct screen *s);
unsigned draw_wide_panel(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h, const char *label);

/* The high score the header shows. A game that passes it takes it along, a lock at a time. */
void draw_set_hi(uint32_t score);

/* What the play screen's foot says from now on; the string is kept, not copied. */
void draw_set_keys(const char *keys);

/* Make the pieces' preview pictures from the sheet. Once, after screen_init. */
void draw_init(struct screen *s);

/* The whole play screen: the panels, the well, the HUD, HOLD and NEXT. For a game's first frame and a resume;
 * after the flip both buffers carry it, so a later frame draws only what changed. */
unsigned draw_frame_full(struct screen *s, const struct game *g);

/* What a frame's events changed: the score on a lock, the lines on a clear, the job, HOLD, NEXT. */
unsigned draw_frame(struct screen *s, const struct game *g, uint32_t events);

/* The piece (sprites 0-3) and, with ghost, its ghost (4-7), or none of them. Shown by the next flip. */
void draw_sprites(struct screen *s, const struct game *g, int ghost_y, int ghost);
void draw_sprites_hide(struct screen *s);

/* The well is a bitmap of its own (the 20 visible rows, and the hidden one just above), copied to the back each frame
 * by draw_well.
 * well_rebuild: all of it from the board. well_lock: after a step that locked a piece, its cells, and white over the
 * rows it cleared. well_tick: once a frame; when the flash is over, the rows above fall. */
void well_rebuild(struct screen *s);
void well_lock(struct screen *s, const struct game *g);
void well_tick(struct screen *s);
int well_flashing(void);     /* 1 while the rows cleared still show */
void well_grey_row(struct screen *s, int row);
unsigned draw_well(struct screen *s);

/* The callout under SHIFT: two lines (either may be empty), and its removal. */
unsigned draw_callout(struct screen *s, const char *line1, const char *line2);
unsigned draw_callout_clear(struct screen *s);

/* A resume's countdown: the play screen again, but the well, HOLD and NEXT empty until play starts (draw_frame_full). */
unsigned draw_well_empty(struct screen *s);
unsigned draw_resume(struct screen *s, const struct game *g);

/* The LINE STOP box (212,148)-(427,340) with OUTPUT, JOB and LAYERS, the NEW HI SHIFT stamp if it is one, and its
 * keys. */
unsigned draw_line_stop(struct screen *s, const struct game *g, int new_hi);

#endif
