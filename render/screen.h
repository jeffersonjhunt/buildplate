/* screen.h: the video foundation — surfaces, the frame's draw list, the flip, and the sprite entries.
 *
 * The screen is one direct 640 layer, double-buffered: layer 0 of type VLT_DIRECT640, reading one of two
 * 640x480 RGB444 surfaces. The flip is vid_layer naming the other surface, which takes effect at the next
 * vertical blank. Every change to the picture is a draw command appended to the frame's list; each frame the
 * loop sends the list for the back screen, flips, then replays the same list on the other screen, so both
 * buffers converge. The falling piece and its ghost are full-resolution sprites: screen_sprite sets an entry, and the
 * flip writes them to the card after the blank, with the picture they belong to.
 *
 * MIT licence: see TRADEMARKS.md. */
#ifndef STAX_SCREEN_H
#define STAX_SCREEN_H

#include <os.h>

/* The frame's draw list, replayed on the other screen after the flip. A command's arguments are up to 45
 * bytes (VOP_TEXT carries 15 + count, and count is clamped to 30 in screen_text). */
#define LIST_ARGMAX 45u

/* The list's budget: the frame's draw list. With the chrome drawn once per game (draw_frame_full) the steady-
 * state frame holds only the well's blit and the parts that changed (the flash and the callout on a clear, the
 * HUD/HOLD/NEXT on their events): a few commands, under the spec's 2 KB. The one-time draw_frame_full frame
 * (the resume, the first countdown after the job card) holds the whole chrome plus the well, the HUD, HOLD and
 * NEXT (about 50 commands), so the list must be large enough for that. 128 x (4 + 4 + 45) bytes is about 7 KB in the
 * screen's BSS. */
#define LIST_MAX 128u

/* A single draw command, as the card takes it. */
struct draw_cmd {
    unsigned op;        /* a VOP_ */
    unsigned arglen;    /* the arguments' bytes */
    unsigned char args[LIST_ARGMAX];
};

/* The well's bitmap: a persistent 160x336 RGB444 surface holding the pixels of the 20 visible rows and the hidden one above.
 * It is the well's source of truth, redrawn only when the well changes (a piece locks, a row clears), and one
 * 160x336 copy per frame blits it to the back. It is 10 columns x 21 rows, 16 pixels a cell. */
#define WELL_W 160u
#define WELL_H 336u      /* the 20 visible rows and the hidden one just above */

/* The pieces' preview pictures, for HOLD and NEXT: each piece centred on the panel's colour in a 64x32 slot, made
 * once from the sheet's cells, so showing one is one copy. */
#define PREV_W 64u
#define PREV_H 32u

/* The sprites the game uses: 0-3 the piece, 4-7 its ghost. */
#define SPR_COUNT 8u

/* The screen's surfaces and the draw list. */
struct screen {
    unsigned scr_a, scr_b;   /* the two 640x480 RGB444 surfaces */
    unsigned sheet;          /* the UI sheet, 640 x SHEET_H RGB444 */
    unsigned font;           /* the font, 256 x 16 bytes */
    unsigned sprimg;         /* the sprite images, I4, 4096 bytes */
    unsigned well;           /* the well's bitmap, WELL_W x WELL_H RGB444 (the locked cells' pixels) */
    unsigned drop;           /* the backdrop: the picture behind everything, 640x480 RGB444 */
    unsigned prev;           /* the pieces' preview pictures, 7 slots of PREV_W x PREV_H RGB444 */
    unsigned front;          /* 0: screen A is shown, 1: screen B is shown */
    unsigned char spr[SPR_COUNT * 8u]; /* the sprite entries, written at the flip */
    struct draw_cmd list[LIST_MAX];
    unsigned int list_len;   /* draw commands pending */
};

/* Find the bundle, allocate the surfaces, load the assets, set up the layer, the display (sprites on, VDF_FULL, the image
 * surface) and the palette. 0 or the error. */
unsigned screen_init(struct screen *s);

/* Append a draw command for the back screen and send it there now. The command's destination surface is
 * rewritten to the back (arg byte 0 for FILL/TEXT, byte 6 for COPY/BLIT). 0, or E_FULL if the list is full. */
unsigned screen_draw(struct screen *s, unsigned op, const void *args, unsigned arglen);

/* Load one of the bundle's screens ("BG01.SCR") into the backdrop surface. The screens shown do not change. 0, or the
 * error, and then the backdrop is plain. */
unsigned screen_load(struct screen *s, const char *name);

/* A plain backdrop, with no picture. */
void screen_plain(struct screen *s);

/* Give up: the display back, "stax: " and what on the errors stream, and out with a non-zero code. */
void screen_fatal(const char *what, const char *name);

/* A one-shot VOP_COPY to named surfaces, sent now and NOT kept in the frame's list (it is not part of this
 * frame's picture, so it is not replayed on the flip): copying into the well's bitmap (the sheet's cell
 * textures into scr.well, or scr.well's rows shifted within itself). Same format source and destination
 * (RGB444). 0 or the card's error. */
unsigned screen_copy_raw(struct screen *s, unsigned src, unsigned sx, unsigned sy,
                         unsigned dst, unsigned dx, unsigned dy, unsigned w, unsigned h);

/* A one-shot VOP_FILL of a named surface, not kept in the list, as screen_copy_raw. */
unsigned screen_fill_raw(unsigned surf, unsigned x, unsigned y, unsigned w, unsigned h, unsigned px);

/* Flip: if anything was drawn, vid_layer names the back (effective at the next vertical blank), then the
 * vertical blank, then the sprite entries are written and the list is replayed on the new back so both buffers
 * converge. If nothing was drawn the flip is skipped: only the blank and the sprites. 0 or the error. */
unsigned screen_flip(struct screen *s);

/* The surfaces the layer shows (front) and the one the loop draws to (back). */
unsigned screen_front_surf(const struct screen *s);
unsigned screen_back_surf(const struct screen *s);

/* Set one sprite entry, written to the card by the next flip (the card's 8-byte layout, little-endian) at index `n`: image `image` (a 256-byte
 * unit), at screen pixels (x, y), depth `depth` (0 hides it), palette group `palofs`. Full resolution. */
void screen_sprite(struct screen *s, unsigned n, unsigned image, unsigned x, unsigned y,
                   unsigned depth, unsigned palofs);

/* The two-half font: a string at (x, y), 16 pixels a glyph, one colour. The face is a 5x7 design drawn 2x in
 * a 16x16 cell; the font's left halves are at codes 32-126 and its right halves at 160-254, so each
 * character is two 8-pixel VOP_TEXT glyphs side by side. The background is not drawn. */
unsigned screen_text(struct screen *s, unsigned x, unsigned y, unsigned fg, const char *str);

#endif
