/* draw.c: the play screen — the game's picture on the double buffer.
 *
 * The well is 10 x 20 visible cells at screen (240,96), 16 pixels a cell, board row 0 at the bottom; the hidden row
 * just above is the sliver at y 80, drawn with the rest. The falling piece and its ghost are sprites. Everything drawn to the screen goes through
 * the draw list, so the flip replays it on the other buffer and the two converge; the well's own bitmap and the
 * previews are surfaces beside them, drawn at once. The places are the mockups' (tools/ooe_mock640.py).
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>

#include "draw.h"
#include "sheet.h"
#include "stax.h"
#include "events.h"

#define ROWS 20          /* the visible rows */
#define TOP  ROWS        /* the hidden row just above, drawn too */
#define FLASH_FRAMES 6

/* A board cell on the screen: column 0-9, row 0-20 (20 is the hidden row just above, at y 80). */
#define WEL_X(c)  ((unsigned)(240 + (c) * 16))
#define WEL_Y(r)  ((unsigned)(96 + (ROWS - 1 - (r)) * 16))
/* A row, 0-20, in the well's bitmap. */
#define ROW_Y(r)  ((unsigned)((TOP - (r)) * 16))

/* The high score in the header: the best there is, the game's own once it is past it. */
static uint32_t hi;
static int hi_due;                      /* it is past it: the header says so a frame later */

/* The flash running in the well's bitmap: frames left, and the rows in sight it covers, bottom up. */
static int flash_left;
static int flash_n;
static int flash_row[4];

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

/* A VOP_COPY from a surface to the back, through the list. */
static unsigned copy_to_back(struct screen *s, unsigned surf, unsigned sx, unsigned sy,
                             unsigned dx, unsigned dy, unsigned w, unsigned h)
{
    unsigned char a[16];
    *(unsigned *)(a + 0) = surf;
    *(unsigned *)(a + 2) = sx;
    *(unsigned *)(a + 4) = sy;
    *(unsigned *)(a + 6) = 0;
    *(unsigned *)(a + 8) = dx;
    *(unsigned *)(a + 10) = dy;
    *(unsigned *)(a + 12) = w;
    *(unsigned *)(a + 14) = h;
    return screen_draw(s, VOP_COPY, a, 16);
}

unsigned draw_backdrop(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h)
{
    return copy_to_back(s, s->drop, x, y, x, y, w, h);
}

/* Part of the sheet to the back, but for its key pixels: those outside a frame's rounded corners, or round the stamp. */
static unsigned blit_key(struct screen *s, unsigned sx, unsigned sy, unsigned dx, unsigned dy, unsigned w, unsigned h)
{
    unsigned char a[24];
    memset(a, 0, sizeof a);
    *(unsigned *)(a + 0) = s->sheet;
    *(unsigned *)(a + 2) = sx;
    *(unsigned *)(a + 4) = sy;
    *(unsigned *)(a + 8) = dx;
    *(unsigned *)(a + 10) = dy;
    *(unsigned *)(a + 12) = w;
    *(unsigned *)(a + 14) = h;
    a[16] = 4;                                  /* KEY: a source pixel of the key's value is not drawn */
    *(unsigned *)(a + 18) = FRAME_KEY;
    return screen_draw(s, VOP_BLIT, a, 24);
}

/* The sheet's cell for a board value (0 empty, 1-7 a piece). */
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

/* ---- The well's bitmap ---- */

static void well_cell(struct screen *s, unsigned cell, int c, int r)
{
    (void)screen_copy_raw(s, s->sheet, cell, 0, s->well, (unsigned)c * 16, ROW_Y(r), 16, 16);
}

/* One row from the board: the empty strip (the sliver has its own empty cell), then its blocks. */
static void well_row(struct screen *s, int r)
{
    int c;
    unsigned char t;
    if (r == TOP) {
        for (c = 0; c < (int)BOARD_W; c++) well_cell(s, CELL_SLIVER, c, r);
    } else {
        (void)screen_copy_raw(s, s->sheet, WELL_ROW_X, WELL_ROW_Y, s->well, 0, ROW_Y(r), WELL_ROW_W, WELL_ROW_H);
    }
    if (board_row_fill(r) == 0) return;
    for (c = 0; c < (int)BOARD_W; c++) {
        t = board_cell(c, r);
        if (t) well_cell(s, cell_of(t), c, r);
    }
}

void well_rebuild(struct screen *s)
{
    int r;
    flash_left = 0;
    for (r = 0; r <= TOP; r++) well_row(s, r);
}

void well_lock(struct screen *s, const struct game *g)
{
    int i;

    /* A lock while the last clear still flashes: the bitmap is a clear behind the board, so take the board as it is. */
    if (flash_left > 0) {
        well_rebuild(s);
        return;
    }
    for (i = 0; i < 4; i++) {
        int c = g->lock_px + SHAPES[g->lock_type][g->lock_rot][i].dx;
        int r = g->lock_py + SHAPES[g->lock_type][g->lock_rot][i].dy;
        if (r <= TOP) well_cell(s, cell_of(g->lock_type), c, r);
    }
    flash_n = 0;
    for (i = 0; i < (int)g->clear_count; i++) {
        int r = g->clear_rows[i];
        if (r > TOP) continue;
        flash_row[flash_n++] = r;
        (void)screen_fill_raw(s->well, 0, ROW_Y(r), WELL_W, 16, C_FLASH);
    }
    /* Rows cleared, though none may be in sight: what is above them still has to fall. */
    if (g->clear_count) flash_left = FLASH_FRAMES;
}

void well_tick(struct screen *s)
{
    int i, r;

    if (flash_left == 0 || --flash_left > 0) return;

    /* Top row first, so a row falling does not move one still to go. */
    for (i = flash_n - 1; i >= 0; i--) {
        r = flash_row[i];
        if (r < TOP)
            (void)screen_copy_raw(s, s->well, 0, 0, s->well, 0, 16, WELL_W, (unsigned)(TOP - r) * 16);
    }
    /* What fell into sight at the top, and the row that was the sliver: its empty cells are another colour. */
    for (r = TOP - flash_n; r <= TOP; r++) well_row(s, r);
}

int well_flashing(void)
{
    return flash_left > 0;
}

void well_grey_row(struct screen *s, int row)
{
    int c;
    if (row < 0 || row > TOP) return;
    for (c = 0; c < (int)BOARD_W; c++) {
        if (board_cell(c, row)) well_cell(s, CELL_GREY, c, row);
    }
}

unsigned draw_well(struct screen *s)
{
    return copy_to_back(s, s->well, 0, 0, WEL_X(0), WEL_Y(TOP), WELL_W, WELL_H);
}

unsigned draw_well_empty(struct screen *s)
{
    int r;
    unsigned e = draw_fill(s, WEL_X(0), WEL_Y(TOP), WELL_W, 16, C_PANEL);
    for (r = 0; r < ROWS && !e; r++)
        e = copy_to_back(s, s->sheet, WELL_ROW_X, WELL_ROW_Y, WEL_X(0), WEL_Y(r), WELL_ROW_W, WELL_ROW_H);
    return e;
}

/* ---- The pieces' previews ---- */

void draw_init(struct screen *s)
{
    int t, i;

    (void)screen_fill_raw(s->prev, 0, 0, PREV_W * 7u, PREV_H, C_PANEL);
    for (t = 1; t < PT_N; t++) {
        int x0 = 9, x1 = 0, y0 = 9, y1 = 0, ox, oy;
        for (i = 0; i < 4; i++) {
            int dx = SHAPES[t][ROT_0][i].dx, dy = SHAPES[t][ROT_0][i].dy;
            if (dx < x0) x0 = dx;
            if (dx > x1) x1 = dx;
            if (dy < y0) y0 = dy;
            if (dy > y1) y1 = dy;
        }
        ox = (t - 1) * (int)PREV_W + ((int)PREV_W - (x1 - x0 + 1) * 16) / 2;
        oy = ((int)PREV_H - (y1 - y0 + 1) * 16) / 2;
        for (i = 0; i < 4; i++) {
            int dx = SHAPES[t][ROT_0][i].dx - x0, dy = y1 - SHAPES[t][ROT_0][i].dy;
            (void)screen_copy_raw(s, s->sheet, cell_of(t), 0, s->prev,
                                  (unsigned)(ox + dx * 16), (unsigned)(oy + dy * 16), 16, 16);
        }
    }
}

static unsigned draw_preview(struct screen *s, int t, unsigned x, unsigned y)
{
    return copy_to_back(s, s->prev, (unsigned)(t - 1) * PREV_W, 0, x, y, PREV_W, PREV_H);
}

#define HOLD_X 80u
#define HOLD_Y 96u
#define NEXT_X 480u
#define NEXT_Y 96u
#define NEXT_PITCH 48u

static unsigned draw_hold(struct screen *s, const struct game *g)
{
    if (g->hold_type == 0) return 0;
    return draw_preview(s, g->hold_type, HOLD_X, HOLD_Y);
}

static unsigned draw_next(struct screen *s, const struct game *g)
{
    unsigned i, e = 0;
    for (i = 0; i < 5 && !e; i++)
        e = draw_preview(s, g->queue[i], NEXT_X, NEXT_Y + i * NEXT_PITCH);
    return e;
}

/* ---- Text, panels, the HUD ---- */

/* v as decimal in `width` digits, zeros in front. buf holds width + 1. */
char *digits(char *buf, uint32_t v, int width)
{
    buf[width] = 0;
    while (width > 0) {
        buf[--width] = (char)('0' + (int)(v % 10));
        v /= 10;
    }
    return buf;
}

/* JOB in two digits and LAYERS in three, more when they need it. */
static char *job_text(char *buf, const struct game *g)
{
    return digits(buf, g->job, g->job > 999 ? 4 : g->job > 99 ? 3 : 2);
}

static char *lines_text(char *buf, const struct game *g)
{
    return digits(buf, g->lines, g->lines > 999 ? 4 : 3);
}

unsigned draw_centred(struct screen *s, unsigned mid, unsigned y, unsigned fg, const char *str)
{
    return screen_text(s, mid - (unsigned)strlen(str) * 8, y, fg, str);
}

/* A frame h high at (x, y): its ends from the sheet at sy, each cap high, and between them the panel, inset from the
 * sides, with its line (line wide) 6 pixels in. */
static unsigned draw_box(struct screen *s, unsigned sy, unsigned w, unsigned cap, unsigned inset, unsigned line,
                         unsigned px, unsigned x, unsigned y, unsigned h)
{
    unsigned mid = h - 2 * cap, e;
    e = blit_key(s, FRAME_X, sy, x, y, w, cap);
    if (!e) e = blit_key(s, FRAME_X, sy + cap, x, y + h - cap, w, cap);
    if (!e) e = draw_fill(s, x + inset, y + cap, w - 2 * inset, mid, C_PANEL);
    if (!e) e = draw_fill(s, x + 6, y + cap, line, mid, px);
    if (!e) e = draw_fill(s, x + w - 6 - line, y + cap, line, mid, px);
    return e;
}

/* The play screen's foot: which keys to press. */
static const char *play_keys = "";

void draw_set_keys(const char *keys)
{
    play_keys = keys;
}

/* A label cut into a panel's line. */
static unsigned draw_label(struct screen *s, unsigned x, unsigned y, const char *label)
{
    unsigned e = draw_fill(s, x + 12, y, (unsigned)strlen(label) * 16 + 9, 14, C_PANEL);
    if (!e) e = screen_text(s, x + 16, y, C_ACCENT, label);
    return e;
}

/* A side panel. */
static unsigned draw_panel(struct screen *s, unsigned x, unsigned y, unsigned h, const char *label)
{
    unsigned e;
    e = draw_box(s, FRAME_SIDE_Y, FRAME_SIDE_W, FRAME_SIDE_CAP, 2, 1, C_LINE, x, y, h);
    if (!e && label) e = draw_label(s, x, y, label);
    return e;
}

/* A panel of any width: a side panel's corners, and fills between them. */
unsigned draw_wide_panel(struct screen *s, unsigned x, unsigned y, unsigned w, unsigned h, const char *label)
{
    const unsigned c = FRAME_SIDE_CAP, right = FRAME_X + FRAME_SIDE_W - FRAME_SIDE_CAP;
    unsigned e;
    e = blit_key(s, FRAME_X, FRAME_SIDE_Y, x, y, c, c);
    if (!e) e = blit_key(s, right, FRAME_SIDE_Y, x + w - c, y, c, c);
    if (!e) e = blit_key(s, FRAME_X, FRAME_SIDE_Y + c, x, y + h - c, c, c);
    if (!e) e = blit_key(s, right, FRAME_SIDE_Y + c, x + w - c, y + h - c, c, c);
    if (!e) e = draw_fill(s, x + c, y + 2, w - 2 * c, h - 4, C_PANEL);
    if (!e) e = draw_fill(s, x + 2, y + c, w - 4, h - 2 * c, C_PANEL);
    if (!e) e = draw_fill(s, x + c, y + 6, w - 2 * c, 1, C_LINE);
    if (!e) e = draw_fill(s, x + c, y + h - 7, w - 2 * c, 1, C_LINE);
    if (!e) e = draw_fill(s, x + 6, y + c, 1, h - 2 * c, C_LINE);
    if (!e) e = draw_fill(s, x + w - 7, y + c, 1, h - 2 * c, C_LINE);
    if (!e) e = draw_label(s, x, y, label);
    return e;
}


unsigned draw_footer(struct screen *s, const char *keys)
{
    unsigned e;
    e = draw_fill(s, 0, 448, 640, 32, C_PANEL);
    if (!e) e = draw_fill(s, 0, 448, 640, 1, C_LINE);
    if (!e) e = draw_centred(s, 320, 457, C_LABEL, keys);
    return e;
}

void draw_set_hi(uint32_t score)
{
    hi = score;
    hi_due = 0;
}

/* The high score in the header, over the last one. */
static unsigned draw_hi(struct screen *s)
{
    char b[10];
    unsigned e = draw_fill(s, 496, 9, 128, 16, C_PANEL);
    if (!e) e = screen_text(s, 496, 9, C_VALUE, digits(b, hi, 8));
    return e;
}

/* One HUD value, over the last one. */
static unsigned draw_value(struct screen *s, unsigned y, unsigned fg, const char *str)
{
    unsigned e = draw_fill(s, 48, y, 144, 16, C_PANEL);
    if (!e) e = screen_text(s, 48, y, fg, str);
    return e;
}

/* The header's high score, up to the game's. */
static unsigned raise_hi(struct screen *s, const struct game *g)
{
    hi = g->score;
    hi_due = 0;
    return draw_hi(s);
}

static unsigned draw_hud(struct screen *s, const struct game *g, uint32_t events)
{
    char b[10];
    unsigned e = 0;
    if (events & EV_LOCK) {
        e = draw_value(s, 228, C_TEXT, digits(b, g->score, 8));
        hi_due = g->score > hi;         /* not now: a lock's frame has enough to draw */
    } else if (hi_due) {
        e = raise_hi(s, g);
    }
    if (!e && events & EV_NEWJOB) e = draw_value(s, 284, C_VALUE, job_text(b, g));
    if (!e && events & EV_CLEAR)  e = draw_value(s, 340, C_TEXT, lines_text(b, g));
    return e;
}

unsigned draw_header(struct screen *s)
{
    unsigned e = draw_fill(s, 0, 0, 640, 31, C_PANEL);
    if (!e) e = draw_fill(s, 0, 31, 640, 1, C_LINE);
    if (!e) e = copy_to_back(s, s->sheet, PLATE24_X, PLATE24_Y, 16, 4, PLATE24_W, PLATE24_H);
    if (!e) e = copy_to_back(s, s->sheet, NAME_X, NAME_Y, 16 + PLATE24_W + 10, 9, NAME_W, NAME_H);
    if (!e) e = screen_text(s, 448, 9, C_LABEL, "HI");
    if (!e) e = draw_hi(s);
    return e;
}

static unsigned draw_chrome(struct screen *s)
{
    unsigned e;

    /* The job's picture, whole; and the header over it */
    e = draw_backdrop(s, 0, 0, 640, 480);
    if (!e) e = draw_header(s);

    if (!e) e = draw_panel(s, 32, 80, 80, "HOLD");
    if (!e) e = draw_panel(s, 32, 176, 192, "SHIFT");
    if (!e) e = draw_panel(s, 432, 80, 272, "NEXT");
    if (!e) e = screen_text(s, 48, 208, C_LABEL, "OUTPUT");
    if (!e) e = screen_text(s, 48, 264, C_LABEL, "JOB");
    if (!e) e = screen_text(s, 48, 320, C_LABEL, "LAYERS");

    /* The well's frame */
    if (!e) e = draw_box(s, FRAME_WELL_Y, FRAME_WELL_W, FRAME_WELL_CAP, 2, 1, C_LINE, 224, 64, 368);

    if (!e) e = draw_footer(s, play_keys);
    return e;
}

unsigned draw_frame_full(struct screen *s, const struct game *g)
{
    unsigned e = draw_chrome(s);
    if (!e) e = draw_well(s);
    if (!e) e = draw_hud(s, g, EV_LOCK | EV_NEWJOB | EV_CLEAR);
    if (!e) e = draw_hold(s, g);
    if (!e) e = draw_next(s, g);
    return e;
}

unsigned draw_frame(struct screen *s, const struct game *g, uint32_t events)
{
    unsigned e = draw_hud(s, g, events);
    if (!e && events & EV_HOLD)  e = draw_hold(s, g);
    if (!e && events & EV_SPAWN) e = draw_next(s, g);
    return e;
}

/* ---- The sprites ---- */

/* One cell of the piece or the ghost; above the hidden row it is out of sight. */
static void cell_sprite(struct screen *s, unsigned n, unsigned image, int c, int r, unsigned pal)
{
    if (r > ROWS) screen_sprite(s, n, 0, 0, 0, 0, 0);
    else screen_sprite(s, n, image, WEL_X(c), WEL_Y(r), 3, pal);
}

void draw_sprites(struct screen *s, const struct game *g, int ghost_y, int ghost)
{
    int i;
    unsigned pal = (unsigned)(g->type - 1);   /* the piece's image, and its palette group */
    for (i = 0; i < 4; i++) {
        int c = g->px + SHAPES[g->type][g->rot][i].dx;
        int dy = SHAPES[g->type][g->rot][i].dy;
        cell_sprite(s, (unsigned)i, pal, c, g->py + dy, pal);
        cell_sprite(s, (unsigned)i + 4, 7, c, ghost ? ghost_y + dy : ROWS + 1, pal);
    }
}

void draw_sprites_hide(struct screen *s)
{
    unsigned i;
    for (i = 0; i < SPR_COUNT; i++) screen_sprite(s, i, 0, 0, 0, 0, 0);
}

/* ---- The callout, pause, game over ---- */

unsigned draw_callout(struct screen *s, const char *line1, const char *line2)
{
    unsigned e = draw_panel(s, 32, 384, 48, 0);
    if (!e) e = draw_centred(s, 120, 391, C_VALUE, line1);
    if (!e) e = draw_centred(s, 120, 409, C_TEXT, line2);
    return e;
}

unsigned draw_callout_clear(struct screen *s)
{
    return draw_backdrop(s, 32, 384, 176, 48);
}

unsigned draw_resume(struct screen *s, const struct game *g)
{
    unsigned e = draw_chrome(s);
    if (!e) e = draw_well_empty(s);
    if (!e) e = draw_hud(s, g, EV_LOCK | EV_NEWJOB | EV_CLEAR);
    return e;
}

unsigned draw_line_stop(struct screen *s, const struct game *g, int new_hi)
{
    char b[10];
    unsigned e;

    e = draw_box(s, FRAME_STOP_Y, FRAME_STOP_W, FRAME_STOP_CAP, 0, 2, C_ALERT, 212, 148, 193);
    if (!e && g->score > hi) e = raise_hi(s, g);        /* the last lock's */
    if (!e) e = draw_centred(s, 320, 170, C_ALERT, "LINE STOP");
    if (!e) e = screen_text(s, 236, 202, C_LABEL, "OUTPUT");
    if (!e) e = screen_text(s, 236, 220, C_VALUE, digits(b, g->score, 8));
    if (!e) e = screen_text(s, 236, 246, C_LABEL, "JOB");
    (void)job_text(b, g);
    if (!e) e = screen_text(s, 404 - (unsigned)strlen(b) * 16, 246, C_TEXT, b);
    if (!e) e = screen_text(s, 236, 266, C_LABEL, "LAYERS");
    (void)lines_text(b, g);
    if (!e) e = screen_text(s, 404 - (unsigned)strlen(b) * 16, 266, C_TEXT, b);
    if (!e && new_hi) e = blit_key(s, STAMP_HI_X, STAMP_HI_Y, STAMP_HI_AT_X, STAMP_HI_AT_Y, STAMP_HI_W, STAMP_HI_H);
    if (!e) e = draw_footer(s, "R RESTART   Q QUIT");
    return e;
}
