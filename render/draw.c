/* draw.c: the play screen — the game's picture on the double buffer.
 *
 * The well is 10 x 20 visible cells at screen (240,96), 16 pixels a cell; the hidden row just above is at
 * y 80. Locked cells, HOLD and NEXT are copies from the UI sheet; the falling piece and its ghost are
 * sprites (draw_sprites). Everything goes through the screen's draw list, so the flip replays it on the
 * other buffer and the two converge.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>

#include "draw.h"
#include "sheet.h"
#include "stax.h"
#include "events.h"

/* The UI's RGB444 colours (the spec's). */
#define C_PANEL   0x111u
#define C_WELL    0x211u
#define C_GRIDL   0x322u
#define C_LINE    0x443u
#define C_LABEL   0x998u
#define C_TEXT    0xEDDu
#define C_ACCENT  0xC50u
#define C_FLASH   0xFFFu

/* The well's cells on screen. A visible row is 0-19 (bottom-up); the hidden row is 20. */
#define WEL_X(c)  (240u + (unsigned)(c) * 16u)
#define WEL_Y(r)  (96u + (unsigned)(r) * 16u)
#define WEL_SLIV  80u   /* the hidden row, just above the playfield */

/* The sheet cell for a piece type (1-7); defined below, used by the well's bitmap rebuild. */
static unsigned cell_of(int t);

/* A VOP_FILL through the list, to the back buffer. */
unsigned draw_fill(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h, unsigned px)
{
    unsigned char a[12];
    *(unsigned *)(a + 0) = 0;
    *(unsigned *)(a + 2) = x;
    *(unsigned *)(a + 4) = y;
    *(unsigned *)(a + 6) = w;
    *(unsigned *)(a + 8) = h;
    *(unsigned *)(a + 10) = px;
    return screen_draw(s, VOP_FILL, a, 12);
}

/* A VOP_COPY from the sheet to the back, through the list. */
static unsigned copy_sheet(struct screen *s, unsigned sx, unsigned sy,
                           unsigned dx, unsigned dy, unsigned w, unsigned h)
{
    unsigned char a[16];
    *(unsigned *)(a + 0) = s->sheet;
    *(unsigned *)(a + 2) = sx;
    *(unsigned *)(a + 4) = sy;
    *(unsigned *)(a + 6) = 0;
    *(unsigned *)(a + 8) = dx;
    *(unsigned *)(a + 10) = dy;
    *(unsigned *)(a + 12) = w;
    *(unsigned *)(a + 14) = h;
    return screen_draw(s, VOP_COPY, a, 16);
}

/* A one-shot VOP_COPY from the sheet into the well's bitmap (not the back, not the list): the sheet's cell
 * texture at (sx, 0) into the bitmap at (dx, dy). The bitmap is the well's pixels, updated only when the well
 * changes, then blitted to the back in one 160x320 copy per frame. */
static void well_stamp_cell(struct screen *s, unsigned sx, unsigned dx, unsigned dy)
{
    (void)screen_copy_raw(s, s->sheet, sx, 0, s->well, dx, dy, 16, 16);
}

/* Reset the well's bitmap to all-empty (the empty well row, 10 empty cells, 20 rows): 20 one-shot copies. */
unsigned well_reset(struct screen *s)
{
    int r;
    for (r = 0; r < 20; r++)
        (void)screen_copy_raw(s, s->sheet, WELL_ROW_X, WELL_ROW_Y, s->well, 0, (unsigned)r * 16, 160, 16);
    return 0;
}

/* Rebuild the well's bitmap from the board: every one of the 20 visible cells, its texture (the block, or the
 * empty cell with its grid dot) from the sheet, into the bitmap. Called on a lock (the board is already
 * post-clear here). 200 one-shot copies, amortised to the lock, not per frame. */
unsigned well_rebuild(struct screen *s)
{
    int c, r;
    for (r = 0; r < 20; r++)
        for (c = 0; c < 10; c++) {
            unsigned char t = board_cell(c, r);
            well_stamp_cell(s, cell_of(t), (unsigned)c * 16, (unsigned)r * 16);
        }
    return 0;
}

/* Blit the well's bitmap to the back at (240, 96), through the list (so the flip replays it and the two
 * buffers converge). One 160x320 copy a frame, in place of the 200 per-cell copies. */
static unsigned well_to_back(struct screen *s)
{
    unsigned char a[16];
    *(unsigned *)(a + 0) = s->well;
    *(unsigned *)(a + 2) = 0;
    *(unsigned *)(a + 4) = 0;
    *(unsigned *)(a + 6) = 0;               /* the destination, set by screen_draw to the back */
    *(unsigned *)(a + 8) = 240u;
    *(unsigned *)(a + 10) = 96u;
    *(unsigned *)(a + 12) = WELL_W;
    *(unsigned *)(a + 14) = WELL_H;
    return screen_draw(s, VOP_COPY, a, 16);
}

/* A VOP_COPY from one back-bufffer cell to another (the row shift), through the list. */
static unsigned copy_back(struct screen *s, unsigned sx, unsigned sy,
                          unsigned dx, unsigned dy, unsigned w, unsigned h)
{
    unsigned char a[16];
    *(unsigned *)(a + 0) = 0;     /* the source, set by screen_draw to the back */
    *(unsigned *)(a + 2) = sx;
    *(unsigned *)(a + 4) = sy;
    *(unsigned *)(a + 6) = 0;
    *(unsigned *)(a + 8) = dx;
    *(unsigned *)(a + 10) = dy;
    *(unsigned *)(a + 12) = w;
    *(unsigned *)(a + 14) = h;
    return screen_draw(s, VOP_COPY, a, 16);
}

static unsigned text(struct screen *s, unsigned x, unsigned y, unsigned fg, const char *str)
{
    return screen_text(s, x, y, fg, str);
}

/* The sheet cell for a piece type (1-7). */
static unsigned cell_of(int t)
{
    switch (t) {
    case PT_I: return CELL_I;
    case PT_O: return CELL_O;
    case PT_T: return CELL_T;
    case PT_S: return CELL_S;
    case PT_Z: return CELL_Z;
    case PT_J: return CELL_J;
    case PT_L: return CELL_L;
    default:   return CELL_EMPTY;
    }
}

static unsigned draw_panel(struct screen *s,
                           unsigned x0, unsigned y0, unsigned x1, unsigned y1,
                           const char *label)
{
    unsigned w = x1 - x0 + 1, h = y1 - y0 + 1;
    unsigned e;

    e = draw_fill(s, x0, y0, w, h, C_PANEL);
    if (e) return e;
    e = draw_fill(s, x0, y0, w, 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, x0, y1, w, 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, x0, y0, 1, h, C_LINE);
    if (e) return e;
    e = draw_fill(s, x1, y0, 1, h, C_LINE);
    if (e) return e;
    if (label) {
        unsigned lw = (unsigned)strlen(label) * 16;   /* 16 px a glyph */
        unsigned lx = x0 + 16;
        e = draw_fill(s, lx - 8, y0 + 2, lw + 8, 16, C_PANEL);
        if (e) return e;
        e = text(s, lx, y0 + 4, C_ACCENT, label);
        if (e) return e;
    }
    return 0;
}

unsigned draw_chrome(struct screen *s)
{
    unsigned e, c;

    /* Backdrop: a plain fill (B7 loads the job's picture). */
    e = draw_fill(s, 0, 0, 640, 480, C_PANEL);
    if (e) return e;

    /* Header: y 0-31 */
    e = draw_fill(s, 0, 0, 640, 32, C_PANEL);
    if (e) return e;
    e = draw_fill(s, 0, 31, 640, 1, C_LINE);
    if (e) return e;
    e = copy_sheet(s, PLATE24_X, PLATE24_Y, 16, 4, PLATE24_W, PLATE24_H);
    if (e) return e;
    e = copy_sheet(s, NAME_X, NAME_Y, 16 + PLATE24_W + 10, 9, NAME_W, NAME_H);
    if (e) return e;
    e = text(s, 520, 9, C_LABEL, "HI");
    if (e) return e;
    e = text(s, 544, 9, C_ACCENT, "00000000");
    if (e) return e;

    /* HOLD panel: (32,80)-(207,159) */
    e = draw_panel(s, 32, 80, 207, 159, "HOLD");
    if (e) return e;

    /* SHIFT panel: (32,176)-(207,367) */
    e = draw_panel(s, 32, 176, 207, 367, "SHIFT");
    if (e) return e;

    /* NEXT panel: (432,80)-(607,351) */
    e = draw_panel(s, 432, 80, 607, 351, "NEXT");
    if (e) return e;

    /* Well: frame (224,64)-(415,431); sliver y 80-95; grid dots. */
    e = draw_fill(s, 224, 64, 192, 368, C_WELL);
    if (e) return e;
    for (c = 0; c < 10; c++) {
        e = draw_fill(s, WEL_X(c), WEL_SLIV, 16, 16, C_PANEL);
        if (e) return e;
    }
    /* The grid dots are in the well's bitmap (the empty cells' textures carry them), so they are not drawn
     * here: the frame's blit shows them, and a filled cell's texture covers its own. */

    /* Footer: y 448-479 */
    e = draw_fill(s, 0, 448, 640, 32, C_PANEL);
    if (e) return e;
    e = draw_fill(s, 0, 448, 640, 1, C_LINE);
    if (e) return e;
    e = text(s, 120, 457, C_LABEL, "ESC QUIT   P PAUSE   C HOLD   SPACE DROP");
    return e;
}

/* The piece's four cells as sprites 0-3, and the ghost's as sprites 4-7 (the ghost's image, index 7). */
void draw_sprites(struct screen *s, const struct game *g, int ghost_y)
{
    unsigned i;
    unsigned img = (unsigned)(g->type - 1);   /* the piece's 256-byte image unit (type 1-7) */
    /* The sprite's palette offset is the group's index (type-1, 0-6): the card takes a 4-bit sprite's colour
     * as palofs * 16 + the pixel, so it names the group, not the byte offset into the palette. */
    unsigned pal = img;

    for (i = 0; i < 4; i++) {
        int dx = SHAPES[g->type][g->rot][i].dx;
        int dy = SHAPES[g->type][g->rot][i].dy;
        int ax = g->px + dx;
        int ay = g->py + dy;
        int gx = g->px + dx;
        int gy = ghost_y + dy;
        unsigned sax, say, sgx, sgy, sdep;

        /* A cell below the well (hidden, ay >= 20) is not drawn as a falling sprite. */
        sax = (ax >= 0 && ax < 10 && ay >= 0) ? WEL_X(ax) : 0;
        say = (ax >= 0 && ax < 10) ? (ay == 20 ? WEL_SLIV : (ay >= 0 ? WEL_Y(ay) : 0)) : 0;
        sdep = (ax >= 0 && ax < 10 && ay >= 0 && ay <= 20) ? 3u : 0u;
        screen_sprite(s, 0 + i, img, sax, say, sdep, pal);

        /* The ghost: same cells, the ghost image, at its landing row. */
        sgx = (gx >= 0 && gx < 10 && gy >= 0) ? WEL_X(gx) : 0;
        sgy = (gx >= 0 && gx < 10) ? (gy == 20 ? WEL_SLIV : (gy >= 0 ? WEL_Y(gy) : 0)) : 0;
        sdep = (gx >= 0 && gx < 10 && gy >= 0 && gy <= 20) ? 3u : 0u;
        screen_sprite(s, 4 + i, 7, sgx, sgy, sdep, pal);
    }
}

/* The HUD values: OUTPUT (8 digits), JOB (2), LAYERS (3). */
static unsigned draw_hud(struct screen *s, const struct game *g)
{
    char b[16];
    uint32_t score = g->score;   /* the score is 32 bits; an `unsigned` (16-bit on this target) would truncate it */
    unsigned job = g->job;
    unsigned lines = g->lines;
    unsigned e;

    b[8] = 0;
    {
        unsigned i;
        for (i = 0; i < 8; i++) {
            b[7 - i] = (char)('0' + score % 10);
            score /= 10;
        }
    }
    e = text(s, 48, 208, C_LABEL, "OUTPUT");
    if (e) return e;
    e = text(s, 48, 228, C_TEXT, b);
    if (e) return e;

    e = text(s, 48, 264, C_LABEL, "JOB");
    if (e) return e;
    b[0] = (char)('0' + job / 10);
    b[1] = (char)('0' + job % 10);
    b[2] = 0;
    e = text(s, 48, 284, C_ACCENT, b);
    if (e) return e;

    e = text(s, 48, 320, C_LABEL, "LAYERS");
    if (e) return e;
    b[3] = 0;
    b[0] = (char)('0' + lines / 100);
    b[1] = (char)('0' + (lines / 10) % 10);
    b[2] = (char)('0' + lines % 10);
    e = text(s, 48, 340, C_TEXT, b);
    return e;
}

/* Clear a panel's inside (its bg) so the piece drawn on it before is gone. */
static unsigned clear_panel(struct screen *s, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    return draw_fill(s, x0 + 1, y0 + 1, x1 - x0 - 1, y1 - y0 - 1, C_PANEL);
}

/* The HUD, the HOLD piece, and the NEXT queue, each as its own command group so the frame draws only the
 * parts that changed. The well's blit is separate (draw_well) and is in every frame's list. */
static unsigned draw_hold(struct screen *s, const struct game *g)
{
    unsigned e;

    e = clear_panel(s, 32, 80, 207, 159);
    if (e) return e;
    if (g->hold_type && !g->hold_used) {
        /* centred in the panel: a 3-4 cell piece, its box at the panel's centre */
        unsigned hb = (unsigned)BOX[g->hold_type];
        int hpix = (int)hb;
        int hx = 32 + ((int)(207 - 32 + 1) - hpix * 16) / 2;
        int hy = 80 + ((int)(159 - 80 + 1) - hpix * 16) / 2;
        int i;
        for (i = 0; i < 4; i++) {
            int dx = SHAPES[g->hold_type][ROT_0][i].dx;
            int dy = SHAPES[g->hold_type][ROT_0][i].dy;
            e = copy_sheet(s, cell_of(g->hold_type), 0, (unsigned)(hx + dx * 16), (unsigned)(hy + dy * 16), 16, 16);
            if (e) return e;
        }
    }
    return 0;
}

static unsigned draw_next(struct screen *s, const struct game *g)
{
    unsigned e;
    int i;

    e = clear_panel(s, 432, 80, 607, 351);
    if (e) return e;
    for (i = 0; i < 5; i++) {
        unsigned t = g->queue[i];
        unsigned sy = 96 + (unsigned)i * 48;   /* the slot's top */
        unsigned hb;
        int cx, cy, j;
        if (!t) continue;
        hb = (unsigned)BOX[t];
        cx = 432 + ((int)(607 - 432 + 1) - (int)hb * 16) / 2;
        cy = (int)sy + ((int)(32) - (int)hb * 16) / 2;
        for (j = 0; j < 4; j++) {
            int dx = SHAPES[t][ROT_0][j].dx;
            int dy = SHAPES[t][ROT_0][j].dy;
            e = copy_sheet(s, cell_of(t), 0, (unsigned)(cx + dx * 16), (unsigned)(cy + dy * 16), 16, 16);
            if (e) return e;
        }
    }
    return 0;
}

/* The well: one 160x320 copy of the well's bitmap to the back. In every frame's list (the flip replays it on
 * the new back, so both buffers keep the well's pixels). The chrome, the HUD, HOLD and NEXT are drawn once per
 * game or on their events, not here: the flip's replay converges the two buffers, so only what changed a frame
 * needs to be in the list. In place of the 200 per-cell copies and the whole chrome, which made each frame too
 * slow for 60 Hz. */
unsigned draw_well(struct screen *s)
{
    return well_to_back(s);
}

/* The frame's dynamic parts, drawn only when `events` says they changed: the HUD and NEXT on a lock (the score,
 * the lines and the queue shift), and HOLD on a hold. The well's blit is not here (draw_well, every frame). */
unsigned draw_frame(struct screen *s, struct game *g, uint32_t events)
{
    unsigned e = 0;

    if (events & EV_LOCK) {
        e = draw_hud(s, g);
        if (e) return e;
        e = draw_next(s, g);
        if (e) return e;
    }
    if (events & EV_HOLD) {
        e = draw_hold(s, g);
        if (e) return e;
    }
    return 0;
}

/* The chrome and the frame's dynamic parts, all at once: the game's first frame (start_game) and the resume
 * from a pause, when the back needs the whole picture rebuilt. After the flip's replay the two buffers carry it,
 * so a later frame draws only what changed (draw_well, draw_frame). */
unsigned draw_frame_full(struct screen *s, struct game *g)
{
    unsigned e;

    e = draw_chrome(s);
    if (e) return e;
    e = well_to_back(s);
    if (e) return e;
    e = draw_hud(s, g);
    if (e) return e;
    e = draw_hold(s, g);
    if (e) return e;
    return draw_next(s, g);
}

/* The flash: the cleared rows, each cell a flash cell, for the six frames. */
unsigned draw_flash(struct screen *s, const int *rows, int count)
{
    int i, c;
    unsigned e;
    for (i = 0; i < count; i++) {
        if (rows[i] < 0 || rows[i] >= 20) continue;
        for (c = 0; c < 10; c++) {
            e = copy_sheet(s, CELL_FLASH, 0, WEL_X(c), WEL_Y(rows[i]), 16, 16);
            if (e) return e;
        }
    }
    return 0;
}

/* The row shift: the cleared rows are gone (the engine already removed them); the rows above fall down by
 * `count`. Copy the well's rows bottom-up (row r -> r+count, r from 19-count down to 0) so a row is never
 * overwritten before it is read, then the empty-row strip into the top `count` rows. The rows between
 * `count` and the highest cleared row are already empty (no full row sits above a higher full row's clear),
 * so the shift is the whole strip down by `count`. */
unsigned draw_row_shift(struct screen *s, const int *rows, int count)
{
    int r, i;
    unsigned e;

    (void)rows;
    if (count <= 0) return 0;
    if (count > 20) count = 20;

    /* The strip above the cleared rows, down by 16*count, bottom-up. */
    for (r = 19 - count; r >= 0; r--) {
        e = copy_back(s, 240u, WEL_Y(r), 240u, WEL_Y(r + count), 160u, 16u);
        if (e) return e;
    }
    /* The empty-row strip into the top `count` rows. */
    for (i = 0; i < count; i++) {
        e = copy_sheet(s, WELL_ROW_X, WELL_ROW_Y, 240u, WEL_Y(19 - i), WELL_ROW_W, WELL_ROW_H);
        if (e) return e;
    }
    return 0;
}

unsigned draw_pause(struct screen *s)
{
    unsigned e;

    /* The well blanked to the backdrop (C_PANEL): the playfield returns to the background, not the well's own
     * texture. One 160x320 fill (in the list). The well's bitmap is left as-is; the resume rebuilds it. */
    e = draw_fill(s, WEL_X(0), WEL_Y(0), WELL_W, WELL_H, C_PANEL);
    if (e) return e;
    /* HOLD and NEXT cleared. */
    e = clear_panel(s, 32, 80, 207, 159);
    if (e) return e;
    return clear_panel(s, 432, 80, 607, 351);
}

/* Grey one row of the well: stamp the grey texture into the well's bitmap (one-shot, not the back) for the
 * row's filled cells, so the frame's blit shows it. Idempotent, so it may be called for a row already greyed. */
unsigned draw_over_row(struct screen *s, int row)
{
    int c;
    if (row < 0 || row >= 20) return 0;
    for (c = 0; c < 10; c++) {
        if (board_cell(c, row))
            well_stamp_cell(s, CELL_GREY, (unsigned)c * 16, (unsigned)row * 16);
    }
    return 0;
}

unsigned draw_line_stop(struct screen *s, const struct game *g)
{
    char b[16];
    unsigned e;

    e = draw_fill(s, 212, 148, 427 - 212 + 1, 340 - 148 + 1, C_PANEL);
    if (e) return e;
    e = draw_fill(s, 212, 148, 427 - 212 + 1, 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, 212, 340, 427 - 212 + 1, 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, 212, 148, 1, 340 - 148 + 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, 427, 148, 1, 340 - 148 + 1, C_LINE);
    if (e) return e;

    e = text(s, 240, 164, C_TEXT, "LINE STOP");
    if (e) return e;

    b[8] = 0;
    {
        uint32_t sc = g->score;   /* 32-bit, as draw_hud */
        unsigned i;
        for (i = 0; i < 8; i++) { b[7 - i] = (char)('0' + sc % 10); sc /= 10; }
    }
    e = text(s, 240, 208, C_LABEL, "OUTPUT");
    if (e) return e;
    e = text(s, 240, 228, C_ACCENT, b);
    if (e) return e;

    b[0] = (char)('0' + g->job / 10);
    b[1] = (char)('0' + g->job % 10);
    b[2] = 0;
    e = text(s, 240, 264, C_LABEL, "JOB");
    if (e) return e;
    e = text(s, 240, 284, C_TEXT, b);
    if (e) return e;

    b[0] = (char)('0' + g->lines / 100);
    b[1] = (char)('0' + (g->lines / 10) % 10);
    b[2] = (char)('0' + g->lines % 10);
    b[3] = 0;
    e = text(s, 240, 320, C_LABEL, "LAYERS");
    if (e) return e;
    e = text(s, 240, 340 - 320 + 2, C_TEXT, b);
    return e;
}

unsigned draw_callout(struct screen *s, const char *text_)
{
    unsigned e;
    e = draw_fill(s, 32, 384, 207 - 32 + 1, 431 - 384 + 1, C_PANEL);
    if (e) return e;
    e = draw_fill(s, 32, 384, 207 - 32 + 1, 1, C_LINE);
    if (e) return e;
    e = draw_fill(s, 32, 431, 207 - 32 + 1, 1, C_LINE);
    if (e) return e;
    return text(s, 48, 400, C_ACCENT, text_);
}
