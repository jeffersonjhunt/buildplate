/* stax.c: STAX for the OO-2, a falling-block game in C with the OO-2 SDK.
 *
 * B1: the frame loop, input, DAS/ARR. B2: the video foundation — surfaces, the draw list, the flip, and the
 * static play screen (header, panels, well, footer).
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <stdlib.h>
#include <os.h>

#include "engine.h"
#include "input.h"
#include "screen.h"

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
    struct screen scr;
    uint32_t last_vsync, elapsed, pressed;
    unsigned e;
    int have_vid;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) fatal(0, 0, "no video card");
    e = vid_open();
    if (e) fatal(0, 0, e == E_BUSY ? "display held" : "video error");
    have_vid = 1;

    e = screen_init(&scr);
    if (e) fatal(have_vid, 0, "screen init");

    e = screen_play_static(&scr);
    if (e) fatal(have_vid, 0, "screen draw");

    e = screen_flip(&scr);
    if (e) fatal(have_vid, 0, "screen flip");

    engine_init(&eng);

    e = input_open();
    if (e) fatal(have_vid, 0, e == E_BUSY ? "keyboard held" : "input error");

    printf("stax: ready\n");

    last_vsync = tm_ms();
    for (;;) {
        input_poll(&eng);
        elapsed = tm_ms() - last_vsync;
        last_vsync = tm_ms();
        engine_tick(&eng, elapsed);
        pressed = engine_press_read(&eng);
        printf("stax: f%u held=%04x pressed=%04x\n", (unsigned)eng.frame,
               (unsigned)eng.held, (unsigned)pressed);
        if (pressed & ACT_QUIT) break;
        vid_vsync();
    }

    in_close();
    vid_close();
    printf("stax: ended\n");
    return 0;
}
