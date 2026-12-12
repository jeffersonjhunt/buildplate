/* stax.c: STAX for the OO-2, a falling-block game in C with the OO-2 SDK.
 *
 * This is unit B0, the scaffold: it checks for the video card, takes the display, and says it is ready; it gives the
 * display back before it ends, however it ends. The engine, the drawing, the music and the sound come in the later
 * units of PLAN.md, on top of this.
 *
 * It reaches the screen only through OODOS (os.h), never the hardware: VID_INFO to see the card, VID_OPEN to take
 * the display, VID_VSYNC for a frame, VID_CLOSE to give it back. The book is the OODOS 2.x Programmer's Guide,
 * chapter 8; the calls are os.h.
 *
 * It prints "stax: ready" when the display is up (the test waits for it) and, on the no-card path, the reason on the
 * errors stream (the test waits for that too). The game's full exit line ("stax: ended, score ...") arrives with the
 * rest of the game.
 *
 * MIT licence: see TRADEMARKS.md (the names are One Off Endeavors', LLC's; the game's code is MIT). */
#include <stdio.h>
#include <os.h>

/* The video card's name, for the errors stream (the test matches on this, not the number). */
static const char *card_name(unsigned e)
{
    switch (e) {
    case E_NODEV:    return "no video card";
    case E_BADARG:   return "no video card";
    case E_BADFS:    return "no video card";
    case E_CHANGED:  return "no video card";
    case E_NOMEDIA:  return "no video card";
    default:         return "video card error";
    }
}

/* One frame: the video card's vertical blank, about 60 times a second. */
int main(void)
{
    struct vid_info vi;
    unsigned e;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) {
        con_eputs("stax: ");
        con_eputs(card_name(e));
        con_eputs("\n");
        os_exit(1);
    }
    e = vid_open();
    if (e) {
        con_eputs("stax: ");
        con_eputs(e == E_BUSY ? "display held" : "video error");
        con_eputs("\n");
        os_exit(1);
    }
    printf("stax: ready\n");
    vid_vsync();
    vid_close();
    printf("stax: ended\n");
    return 0;
}
