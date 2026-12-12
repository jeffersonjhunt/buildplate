/* screen.h: the video foundation — surfaces, the draw list, the flip, and the static play screen.
 *
 * The screen is one direct 640 layer, double-buffered: layer 0 of type VLT_DIRECT640, reading one of two
 * 640x480 RGB444 surfaces. The flip is vid_layer naming the other surface, which takes effect at the next
 * vertical blank. Every change to the picture is a draw command appended to the frame's list; each frame the
 * loop sends the list for the back screen, flips, then replays the same list on the other screen.
 *
 * MIT licence: see TRADEMARKS.md. */
#ifndef STAX_SCREEN_H
#define STAX_SCREEN_H

#include <os.h>

/* The screen's surfaces and the draw list. */
struct screen {
    unsigned scr_a, scr_b;   /* the two 640x480 RGB444 surfaces */
    unsigned sheet;          /* the UI sheet, 640 x SHEET_H RGB444 */
    unsigned font;           /* the font, 256 x 16 bytes */
    unsigned sprimg;         /* the sprite images, 128x64 I4 (4096 bytes of 4-bit sprite data) */
    unsigned front;          /* 0: screen A is shown, 1: screen B is shown */
    unsigned int list_len;   /* draw commands pending */
};

/* Allocate the surfaces, load the assets, set up the layer and display. 0 or the error. */
unsigned screen_init(struct screen *s);

/* Append a draw command for the back screen. 0 or E_FULL if the list is full. */
unsigned screen_draw(struct screen *s, unsigned op, const void *args, unsigned arglen);

/* Send all pending draw commands to the back screen, flip, and replay on the new back. */
unsigned screen_flip(struct screen *s);

/* Draw the play screen's static parts (header, panels, empty well, footer) over a plain backdrop. */
unsigned screen_play_static(struct screen *s);

#endif
