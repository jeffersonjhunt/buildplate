/* screen.c: the video foundation — surfaces, the double buffer, the frame's draw list, the flip, and the
 * full-resolution sprite entries.
 *
 * Surfaces: Screen A and B (640x480 RGB444), the UI sheet (640xSHEET_H RGB444), the font (256x16 I8), and the
 * sprite images (I4, 4096 bytes: sixteen 16x16 4-bit images on 256-byte boundaries). Loaded by vid_fload.
 * Layer 0 is VLT_DIRECT640, reading the front surface; the back is the other. Every draw command is sent to
 * the back and kept in the frame's list; the flip names the back, waits for the blank, and replays the list
 * on the new back. The piece and ghost are full-resolution sprites (VDF_FULL), depth 3, in front of layer 0.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>

#include "screen.h"
#include "sheet.h"

/* The UI's RGB444 colours (the spec's, 12 bits). */
#define C_PANEL   0x111u
#define C_WELL    0x211u
#define C_LINE    0x443u
#define C_LABEL   0x998u
#define C_TEXT    0xEDDu
#define C_ACCENT  0xC50u

/* The seven pieces' sprite palette groups, 16 colours each, one 16-colour block in the program's palette
 * per piece. Entry 0 of each block is transparent; 1-7 are the block's colours in the sprite image's index
 * order (highlight, upper face, lower face, shade, light, dark, white). Built from the same values
 * tools/mkuisheet.py uses (block_cells' traversal). The ghost image's index 1 (its dotted edge) reads the
 * group's highlight. */
static const uint16_t PAL_GROUPS[7][16] = {
    { 0x000, 0x6EF, 0x4DE, 0x1BC, 0x19A, 0x8EF, 0x177, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0xFD5, 0xFC3, 0xF90, 0xC70, 0xFE8, 0x950, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0xC8F, 0xB6F, 0x93D, 0x72A, 0xD9F, 0x517, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0x8F8, 0x6E6, 0x3B3, 0x293, 0xAF9, 0x162, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0xF86, 0xF64, 0xE31, 0xB31, 0xF98, 0x821, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0x8AF, 0x68F, 0x35E, 0x24B, 0xABF, 0x128, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
    { 0x000, 0xF94, 0xE72, 0xB40, 0x930, 0xFA6, 0x620, 0xFFF, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 },
};
/* The palette offset of a piece's (type 1-7) 16-colour block. */
#define PAL_OF(type)  ((unsigned)((type) - 1) * 16u)

static void fatal(const char *what)
{
    con_eputs("stax: ");
    con_eputs(what);
    con_eputs("\n");
    os_exit(1);
}

/* The surface the layer shows, and the one drawn to. */
unsigned screen_front_surf(const struct screen *s)
{
    return s->front ? s->scr_b : s->scr_a;
}

unsigned screen_back_surf(const struct screen *s)
{
    return s->front ? s->scr_a : s->scr_b;
}

static unsigned load_file(unsigned surf, const char *path)
{
    unsigned e, fh;
    unsigned long n;

    e = fs_open(path, FSO_READ, &fh);
    if (e) { fatal("no asset"); return e; }
    e = vid_fload(surf, fh, 0, 0, &n);
    fs_close(fh);
    if (e) fatal("asset load");
    return e;
}

/* The 256-entry program palette, built once in screen_init. Static (BSS): 512 bytes is far over the 65816
 * back end's 255-byte stack-frame limit, so it cannot be a local. */
static uint16_t g_pal[256];

unsigned screen_init(struct screen *s)
{
    struct vid_info vi;
    struct vid_surface vs;
    unsigned e;
    unsigned i;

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

    vs.len = sizeof vs;
    vs.width = WELL_W; vs.height = WELL_H;
    vs.format = VFMT_RGB444; vs.flags = VSF_CLEAR;
    e = vid_alloc(&vs, &s->well);
    if (e) fatal("no room for the well bitmap");

    e = load_file(s->sheet, "SYSTEM:STAX.UI");
    if (e) return e;
    e = load_file(s->font, "SYSTEM:STAX.FNT");
    if (e) return e;
    e = load_file(s->sprimg, "SYSTEM:STAX.SPR");
    if (e) return e;

    /* The program's palette: the seven pieces' 16-colour blocks, one block per piece, transparent leading. */
    for (i = 0; i < 256; i++)
        g_pal[i] = 0x0000;
    for (i = 0; i < 7; i++) {
        unsigned j;
        for (j = 0; j < 16; j++)
            g_pal[i * 16 + j] = PAL_GROUPS[i][j];
    }
    e = vid_palset(0, 256, g_pal);
    if (e) fatal("palette");

    /* Layer 0: the front surface, a direct 640. */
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

    /* The display: sprites on, full resolution, the image surface named. VDW_SPRIMG must be set, or the card
     * draws no sprite (the call still returns 0). */
    {
        struct vid_display vd;
        vd.len = sizeof vd;
        vd.which = VDW_SPRITES | VDW_SPRIMG;
        vd.flags = VDF_SPRITES | VDF_FULL;
        vd.border = 0;
        vd.sprimg = s->sprimg;
        e = vid_display(&vd);
        if (e) fatal("display setup");
    }

    return 0;
}

/* Send one draw command to the back, its destination rewritten to the back, and keep it in the list. */
static unsigned send_back(struct screen *s, unsigned op, unsigned char *a, unsigned arglen)
{
    unsigned back = screen_back_surf(s);
    if (op == VOP_FILL || op == VOP_TEXT) {
        *(unsigned *)(a + 0) = back;
    } else if (op == VOP_COPY) {
        *(unsigned *)(a + 6) = back;
    }
    return vid_draw(op, a, arglen);
}

unsigned screen_draw(struct screen *s, unsigned op, const void *args, unsigned arglen)
{
    struct draw_cmd *c;
    unsigned e;
    unsigned char a[LIST_ARGMAX];

    if (arglen > LIST_ARGMAX) return E_BADARG;
    if (s->list_len >= LIST_MAX) return E_FULL;

    memcpy(a, args, arglen);
    e = send_back(s, op, a, arglen);
    if (e) return e;

    c = &s->list[s->list_len];
    c->op = op;
    c->arglen = arglen;
    memcpy(c->args, a, arglen);
    s->list_len++;
    return 0;
}

/* A one-shot VOP_COPY to named surfaces, not kept in the list (it updates the well's bitmap, which is not this
 * frame's picture, so it is not replayed). The source and destination must be the same format (RGB444). */
unsigned screen_copy_raw(struct screen *s, unsigned src, unsigned sx, unsigned sy,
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
    (void)s;
    return vid_draw(VOP_COPY, a, 16);
}

/* Replay the frame's list on the named surface (both buffers converge after the flip). */
static unsigned replay(struct screen *s, unsigned surf)
{
    unsigned i, e = 0;
    for (i = 0; i < s->list_len; i++) {
        struct draw_cmd *c = &s->list[i];
        unsigned char a[LIST_ARGMAX];
        memcpy(a, c->args, c->arglen);
        if (c->op == VOP_FILL || c->op == VOP_TEXT) {
            *(unsigned *)(a + 0) = surf;
        } else if (c->op == VOP_COPY) {
            *(unsigned *)(a + 6) = surf;
        }
        e = vid_draw(c->op, a, c->arglen);
        if (e) break;
    }
    return e;
}

unsigned screen_flip(struct screen *s)
{
    unsigned e;

    if (s->list_len == 0) {
        /* nothing drawn: no flip, only the blank (the spec's rule). */
        e = vid_vsync();
        s->last_vsync = tm_ms();
        return e;
    }

    /* Name the back, effective at the next vertical blank. */
    {
        struct vid_layer vl;
        vl.len = sizeof vl;
        vl.layer = 0;
        vl.which = VLW_MAP;
        vl.flags = VLF_ON;
        vl.config = VLT_DIRECT640;
        vl.map = screen_back_surf(s);
        vl.tile = 0;
        vl.hscroll = 0;
        vl.vscroll = 0;
        vl.palofs = 0;
        e = vid_layer(&vl);
        if (e) return e;
    }

    e = vid_vsync();
    s->last_vsync = tm_ms();   /* the catch-up's clock origin: the elapsed time runs from this blank */
    if (e) return e;

    /* Both buffers show the same picture: replay on the surface just uncovered (the new back). */
    s->front ^= 1;
    e = replay(s, screen_back_surf(s));
    s->list_len = 0;
    return e;
}

void screen_sprite(struct screen *s, unsigned n, unsigned image, unsigned x, unsigned y,
                   unsigned depth, unsigned palofs)
{
    uint8_t e[8];

    /* The card's 8-byte entry, little-endian (oo-2 hw/design.md, the sprite entry):
     *   bytes 0-1  the image's offset into SPRIMG, in 256-byte units (4 bits a pixel: bit 15 clear)
     *   bytes 2-3  X, 10 bits: byte 2 = x & 0xFF, byte 3 = 0x80 | ((x >> 8) & 3) (bit 7 = FULL, set while
     *               SPRCTL's FULL is on; the high 2 bits of X in bits 1-0)
     *   bytes 4-5  Y, 10 bits: byte 4 = y & 0xFF, byte 5 = (y >> 8) & 3
     *   byte 6     bits 0-1 flip (0), bits 2-3 depth (0 hides), bits 4-7 collision groups (0)
     *   byte 7     bits 0-3 the palette offset; bits 4-5 the width; bits 6-7 the height. A 16x16 sprite is
     *               size code 1 for both, so bits 4-5 = 1 and bits 6-7 = 1 -> 0x50. */
    e[0] = (uint8_t)image;
    e[1] = 0;
    e[2] = (uint8_t)(x & 0xFFu);
    e[3] = (uint8_t)(0x80u | ((x >> 8) & 0x3u));
    e[4] = (uint8_t)(y & 0xFFu);
    e[5] = (uint8_t)((y >> 8) & 0x3u);
    e[6] = (uint8_t)((depth & 0x3u) << 2);
    e[7] = (uint8_t)((palofs & 0x0Fu) | 0x50u);

    (void)vid_sprites(n, 1, e);
    (void)s;
}

/* One 8-pixel half of the font: `chars` (n of them) at (x, y), through the draw list. */
static unsigned text_half(struct screen *s, unsigned x, unsigned y,
                          unsigned fg, const uint8_t *chars, unsigned n)
{
    unsigned char a[45];   /* 15 header bytes + n (n up to 30, the clamp in screen_text) */
    *(unsigned *)(a + 0) = 0;                    /* the destination, set by screen_draw to the back */
    *(unsigned *)(a + 2) = x;
    *(unsigned *)(a + 4) = y;
    *(unsigned *)(a + 6) = s->font;
    a[8] = 16;                                  /* the font's height, in pixels */
    a[9] = 0;                                   /* flags: the background is transparent (not the console's) */
    *(unsigned *)(a + 10) = fg;
    *(unsigned *)(a + 12) = 0;
    a[14] = (unsigned char)n;
    memcpy(a + 15, chars, n);
    return screen_draw(s, VOP_TEXT, a, 15 + n);
}

unsigned screen_text(struct screen *s, unsigned x, unsigned y, unsigned fg, const char *str)
{
    unsigned n = (unsigned)strlen(str);
    unsigned i;
    uint8_t right[64];
    unsigned e;

    if (n > 30) n = 30;
    for (i = 0; i < n; i++) {
        right[i] = (uint8_t)(str[i] + 128);     /* the right half of each glyph */
    }
    /* Left half at x, right half at x+8, so each 16-pixel glyph is whole. */
    e = text_half(s, x, y, fg, (const uint8_t *)str, n);
    if (e) return e;
    return text_half(s, x + 8, y, fg, right, n);
}
