/* screen.c: the video foundation for B2.
 *
 * Surfaces: Screen A and B (640x480 RGB444), the UI sheet (640x180 RGB444), the font (256x16 I8), and the
 * sprite images (64x64 I8, holding the 4096-byte sprite data). Loaded from the card's file system by
 * vid_fload. The layer is VLT_DIRECT640 on layer 0, reading Screen A.
 *
 * For B2 the play screen is static: screen_play_static draws the header, panels, well and footer to Screen A,
 * screen_flip waits for the vertical blank. From B6 on the frame loop will draw to the back surface and flip
 * via vid_layer; the two screens and the front flag are in place for that.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>

#include "screen.h"
#include "sheet.h"

#define C_PANEL   0x111u
#define C_WELL    0x211u
#define C_GRIDL   0x322u
#define C_LINE    0x443u
#define C_LABEL   0x998u
#define C_TEXT    0xEDDu
#define C_ACCENT  0xC50u

static void fatal(const char *what)
{
    con_eputs("stax: ");
    con_eputs(what);
    con_eputs("\n");
    os_exit(1);
}

static unsigned fill(unsigned surf, unsigned x, unsigned y, unsigned w, unsigned h, unsigned px)
{
    return vid_fill(surf, x, y, w, h, px);
}

static unsigned copy(unsigned src, unsigned sx, unsigned sy,
                     unsigned dst, unsigned dx, unsigned dy, unsigned w, unsigned h)
{
    unsigned char a[16];
    *(unsigned *)(a + 0) = src;
    *(unsigned *)(a + 2) = sx;
    *(unsigned *)(a + 4) = sy;
    *(unsigned *)(a + 6) = dst;
    *(unsigned *)(a + 8) = dx;
    *(unsigned *)(a + 10) = dy;
    *(unsigned *)(a + 12) = w;
    *(unsigned *)(a + 14) = h;
    return vid_draw(VOP_COPY, a, 16);
}

static unsigned text(unsigned surf, unsigned x, unsigned y,
                     unsigned font_surf, unsigned fg, const char *str)
{
    unsigned n = (unsigned)strlen(str);
    unsigned char a[64];
    if (n > 48) n = 48;
    *(unsigned *)(a + 0) = surf;
    *(unsigned *)(a + 2) = x;
    *(unsigned *)(a + 4) = y;
    *(unsigned *)(a + 6) = font_surf;
    a[8] = 16;   /* font height in pixels */
    a[9] = 1;    /* font width in units of 8 px */
    *(unsigned *)(a + 10) = fg;
    *(unsigned *)(a + 12) = 0;
    a[14] = (unsigned char)n;
    memcpy(a + 15, str, n);
    return vid_draw(VOP_TEXT, a, 15 + n);
}

unsigned screen_init(struct screen *s)
{
    struct vid_info vi;
    struct vid_surface vs;
    unsigned e, fh;
    unsigned long n;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) return e;

    s->front = 0;
    s->list_len = 0;

    vs.len = sizeof vs;
    vs.width = 640; vs.height = 480;
    vs.format = VFMT_RGB444; vs.flags = VSF_CLEAR;
    e = vid_alloc(&vs, &s->scr_a);
    if (e) fatal("no room for screen A");

    vs.len = sizeof vs;
    vs.width = 640; vs.height = 480;
    vs.format = VFMT_RGB444; vs.flags = VSF_CLEAR;
    e = vid_alloc(&vs, &s->scr_b);
    if (e) fatal("no room for screen B");

    vs.len = sizeof vs;
    vs.width = 640; vs.height = SHEET_H;
    vs.format = VFMT_RGB444; vs.flags = 0;
    e = vid_alloc(&vs, &s->sheet);
    if (e) fatal("no room for sheet");

    vs.len = sizeof vs;
    vs.width = 256; vs.height = 16;
    vs.format = VFMT_I8; vs.flags = 0;
    e = vid_alloc(&vs, &s->font);
    if (e) fatal("no room for font");

    vs.len = sizeof vs;
    vs.width = 128; vs.height = 64;
    vs.format = VFMT_I4; vs.flags = 0;
    e = vid_alloc(&vs, &s->sprimg);
    if (e) fatal("no room for sprites");

    e = fs_open("SYSTEM:STAX.UI", FSO_READ, &fh);
    if (e) fatal("no STAX.UI");
    e = vid_fload(s->sheet, fh, 0, 0, &n);
    fs_close(fh);
    if (e) fatal("sheet load");

    e = fs_open("SYSTEM:STAX.FNT", FSO_READ, &fh);
    if (e) fatal("no STAX.FNT");
    e = vid_fload(s->font, fh, 0, 0, &n);
    fs_close(fh);
    if (e) fatal("font load");

    e = fs_open("SYSTEM:STAX.SPR", FSO_READ, &fh);
    if (e) fatal("no STAX.SPR");
    e = vid_fload(s->sprimg, fh, 0, 0, &n);
    fs_close(fh);
    if (e) fatal("sprite load");

    {
        struct vid_layer vl;
        vl.len = sizeof vl;
        vl.layer = 0;
        vl.which = VLW_ON | VLW_CONFIG | VLW_MAP;
        vl.flags = VLF_ON;
        vl.config = VLT_DIRECT640;
        vl.map = s->scr_a;
        vl.tile = 0;
        vl.hscroll = 0;
        vl.vscroll = 0;
        vl.palofs = 0;
        e = vid_layer(&vl);
        if (e) fatal("layer setup");
    }

    {
        struct vid_display vd;
        vd.len = sizeof vd;
        vd.which = VDW_SPRITES;
        vd.flags = VDF_SPRITES | VDF_FULL;
        vd.border = 0;
        vd.sprimg = s->sprimg;
        e = vid_display(&vd);
        if (e) fatal("display setup");
    }

    return 0;
}

unsigned screen_draw(struct screen *s, unsigned op, const void *args, unsigned arglen)
{
    unsigned char a[64];
    unsigned i;
    if (arglen > sizeof a) return E_BADARG;
    memcpy(a, args, arglen);
    if (op == VOP_FILL || op == VOP_TEXT) {
        *(unsigned *)(a + 0) = s->scr_a;
    } else if (op == VOP_COPY) {
        *(unsigned *)(a + 6) = s->scr_a;
    }
    i = vid_draw(op, a, arglen);
    return i;
}

/* For B2 the screen is static: the flip is only a vsync. The real double-buffer flip (vid_layer naming the
 * other surface) is deferred to B6, where dynamic drawing needs it. The emulator's vid_layer MAP change
 * does not take effect reliably, so the flip is a no-op until that is resolved. */
unsigned screen_flip(struct screen *s)
{
    unsigned e;
    e = vid_vsync();
    s->list_len = 0;
    return e;
}

static unsigned draw_panel(unsigned surf,
                           unsigned x0, unsigned y0, unsigned x1, unsigned y1,
                           unsigned font_surf, const char *label)
{
    unsigned w = x1 - x0 + 1, h = y1 - y0 + 1;
    unsigned e;

    e = fill(surf, x0, y0, w, h, C_PANEL);
    if (e) return e;
    e = fill(surf, x0, y0, w, 1, C_LINE);
    if (e) return e;
    e = fill(surf, x0, y1, w, 1, C_LINE);
    if (e) return e;
    e = fill(surf, x0, y0, 1, h, C_LINE);
    if (e) return e;
    e = fill(surf, x1, y0, 1, h, C_LINE);
    if (e) return e;
    if (label) {
        unsigned lw = (unsigned)strlen(label) * 8;
        unsigned lx = x0 + 16;
        e = fill(surf, lx - 4, y0, lw + 8, 14, C_PANEL);
        if (e) return e;
        e = text(surf, lx, y0, font_surf, C_ACCENT, label);
        if (e) return e;
    }
    return 0;
}

unsigned screen_play_static(struct screen *s)
{
    unsigned back = s->scr_a;
    unsigned e, c, r;

    e = fill(back, 0, 0, 640, 480, C_PANEL);
    if (e) return e;

    /* Header: y 0-31 */
    e = fill(back, 0, 0, 640, 32, C_PANEL);
    if (e) return e;
    e = fill(back, 0, 31, 640, 1, C_LINE);
    if (e) return e;
    e = copy(s->sheet, PLATE24_X, PLATE24_Y, back, 16, 4, PLATE24_W, PLATE24_H);
    if (e) return e;
    e = copy(s->sheet, NAME_X, NAME_Y, back, 16 + PLATE24_W + 10, 9, NAME_W, NAME_H);
    if (e) return e;
    e = text(back, 520, 9, s->font, C_LABEL, "HI");
    if (e) return e;
    e = text(back, 544, 9, s->font, C_ACCENT, "00000000");
    if (e) return e;

    /* HOLD panel: (32,80)-(207,159) */
    e = draw_panel(back, 32, 80, 207, 159, s->font, "HOLD");
    if (e) return e;

    /* SHIFT panel: (32,176)-(207,367) */
    e = draw_panel(back, 32, 176, 207, 367, s->font, "SHIFT");
    if (e) return e;
    e = text(back, 48, 208, s->font, C_LABEL, "OUTPUT");
    if (e) return e;
    e = text(back, 48, 228, s->font, C_TEXT, "00000000");
    if (e) return e;
    e = text(back, 48, 264, s->font, C_LABEL, "JOB");
    if (e) return e;
    e = text(back, 48, 284, s->font, C_ACCENT, "01");
    if (e) return e;
    e = text(back, 48, 320, s->font, C_LABEL, "LAYERS");
    if (e) return e;
    e = text(back, 48, 340, s->font, C_TEXT, "000");
    if (e) return e;

    /* NEXT panel: (432,80)-(607,351) */
    e = draw_panel(back, 432, 80, 607, 351, s->font, "NEXT");
    if (e) return e;

    /* Well: frame (224,64)-(415,431) */
    e = fill(back, 224, 64, 192, 368, C_WELL);
    if (e) return e;
    /* Sliver row: y 80-95 */
    for (c = 0; c < 10; c++) {
        e = fill(back, 240 + c * 16, 80, 16, 16, C_PANEL);
        if (e) return e;
    }
    /* Grid dots: bottom-right pixel of each cell */
    for (r = 0; r < 20; r++) {
        for (c = 0; c < 10; c++) {
            e = fill(back, 240 + c * 16 + 15, 96 + r * 16 + 15, 1, 1, C_GRIDL);
            if (e) return e;
        }
    }

    /* Footer: y 448-479 */
    e = fill(back, 0, 448, 640, 32, C_PANEL);
    if (e) return e;
    e = fill(back, 0, 448, 640, 1, C_LINE);
    if (e) return e;
    e = text(back, 160, 457, s->font, C_LABEL, "ESC PAUSE   C HOLD   SPACE DROP");
    if (e) return e;

    return 0;
}
