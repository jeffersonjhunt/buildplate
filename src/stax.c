/* stax.c: STAX for the OO-2, a falling-block game in C with the OO-2 SDK.
 *
 * This is unit B1, the frame and input: it takes the display and the keyboard, and runs the game's frame loop.
 * Each frame it drains the keyboard's events into the engine's held and pressed masks (input.c), advances DAS and
 * ARR and the frame count (engine.c), prints a debug line of the masks and the frame count on the console, and
 * waits for the video card's vertical blank (vid_vsync, about 60 times a second). It ends on the quit key (esc),
 * giving the display and the keyboard back before it does.
 *
 * It reaches the cards only through OODOS (os.h): vid_info to see the video card, vid_open to take the display,
 * in_open to take the keyboard, in_read for the events, vid_vsync for a frame, tm_ms for the clock. The book is the
 * OODOS 2.x Programmer's Guide, chapters 7 and 8.
 *
 * The debug line (stax: f<N> held=<HEX> pressed=<HEX>) is how the test reads the masks on COM1; it is removed when
 * B6 adds the play screen's drawing (docs/B1-plan.md, question 5). The game's full exit line arrives with the rest
 * of the game.
 *
 * MIT licence: see TRADEMARKS.md (the names are One Off Endeavors', LLC's; the game's code is MIT). */
#include <stdio.h>
#include <stdlib.h>
#include <os.h>

#include "engine.h"
#include "input.h"

/* Give the cards back and exit: the test matches on the reason, not the number. */
static void fatal(int have_vid, int have_in, const char *what)
{
    if (have_in) in_close();
    if (have_vid) vid_close();
    con_eputs("stax: ");
    con_eputs(what);
    con_eputs("\n");
    os_exit(1);
}

int main(void)
{
    struct vid_info vi;
    struct engine eng;
    uint32_t last_vsync, elapsed, pressed;
    unsigned e;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) fatal(0, 0, "no video card");
    e = vid_open();
    if (e) fatal(0, 0, e == E_BUSY ? "display held" : "video error");

    engine_init(&eng);

    e = input_open();
    if (e) fatal(1, 0, e == E_BUSY ? "keyboard held" : "input error");

    printf("stax: ready\n");

    last_vsync = tm_ms();
    for (;;) {
        input_poll(&eng);
        vid_vsync();
        elapsed = tm_ms() - last_vsync;
        last_vsync = tm_ms();
        engine_tick(&eng, elapsed);
        pressed = engine_press_read(&eng);
        printf("stax: f%u held=%04x pressed=%04x\n", (unsigned)eng.frame,
               (unsigned)eng.held, (unsigned)pressed);
        if (pressed & ACT_QUIT) break;
    }

    in_close();
    vid_close();
    printf("stax: ended\n");
    return 0;
}
