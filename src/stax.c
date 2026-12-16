/* stax.c: STAX for the OO-2, a falling-block game in C with the OO-2 SDK.
 *
 * B6: the play screen — the state machine (title, job card, countdown, playing, paused, game over), the
 * main loop in the spec's order (draw the frame's list to the back, flip, the vertical blank, the sprites,
 * the input, the engine step, the catch-up), the piece and ghost sprites, and the -T built-in replay.
 *
 * The input goes through g.eng: input_poll (or the replay's engine_press) sets the held and pressed masks,
 * and game_step reads them (eff = g.eng.held). The screen is drawn to the back buffer each frame and
 * flipped by vid_layer; the frame's draw list is replayed on the other buffer so the two converge.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>

#include "engine.h"
#include "input.h"
#include "events.h"
#include "screen.h"
#include "draw.h"
#include "sheet.h"

/* The states (the spec's flow). */
enum {
    ST_TITLE = 0,
    ST_JOBCARD,
    ST_COUNTDOWN,
    ST_PLAYING,
    ST_PAUSED,
    ST_OVER,
};

/* The -T replay's actions, one per frame of the script. A fixed rng_seed (from game_init) makes the run
 * deterministic, so its final score and the board's sum are golden. */
enum {
    T_NONE  = 0,
    T_RIGHT = 1,
    T_LEFT  = 2,
    T_HARD  = 3,
    T_DOWN  = 4,
    T_ROT   = 5,
};

/* The replay script: one entry per frame (T_MAXFRAME frames). T_NONE is no input; the held moves (right,
 * left, down) are pressed for one frame and released the next, so each is a single-frame nudge. A fixed
 * rng_seed (from game_init) makes the run deterministic, so its final score and the board's sum are golden. */
#define T_MAXFRAME 120u
#define T_SEED     12345u

static const unsigned TSCRIPT[T_MAXFRAME] = {
    /* frames 0-119, in order */
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_RIGHT, T_RIGHT, T_RIGHT, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_LEFT, T_LEFT, T_LEFT, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_ROT, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_RIGHT, T_RIGHT, T_RIGHT, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_LEFT, T_LEFT, T_LEFT, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
    T_DOWN, T_DOWN, T_DOWN, T_NONE, T_NONE,
    T_HARD, T_NONE, T_NONE, T_NONE, T_NONE,
    T_NONE, T_NONE, T_NONE, T_NONE, T_NONE,
};

/* The screen and the game. */
static struct screen scr;
static struct game   g;

/* The state machine's locals. */
static int      replay;             /* 1 when running -T */
static int      over_rows;          /* game over: the grey rows done so far */
static int      over_done;          /* game over: the grey is done and the LINE STOP box is up */
static int      callout_frames;     /* frames left on the callout */
static char     callout[16];        /* the callout's text */
static int      flash_frames;       /* frames left on the line-clear flash */
static int      flash_rows[4];      /* the cleared rows (board y, bottom-up) */
static int      flash_shift_done;   /* the shift is done for this clear */
static int      jobcard_frames;     /* frames left on the job card */
static int      countdown_frames;   /* frames left on the countdown */
static int      over_entered;       /* game over: the first over frame has run (the well is rebuilt, the grey starts) */
static int      line_stop_drawn;    /* game over: the LINE STOP box has been drawn (once) */
static int      cd_full;            /* the countdown needs the whole frame drawn (the chrome, after the job card) */

/* The UI's RGB444 colours (the spec's). */
#define C_PANEL   0x111u
#define C_WELL    0x211u
#define C_LINE    0x443u
#define C_LABEL   0x998u
#define C_TEXT    0xEDDu
#define C_ACCENT  0xC50u

static void exit_replay_or_normal(void);

static void fatal(int have_vid, const char *what)
{
    if (have_vid) vid_close();
    con_eputs("stax: ");
    con_eputs(what);
    con_eputs("\n");
    os_exit(1);
}

/* The board's checksum: the sum of its cells (for the -T golden). */
static unsigned long board_sum(void)
{
    unsigned long sum = 0;
    int x, y;
    for (y = 0; y < (int)BOARD_H; y++) {
        for (x = 0; x < (int)BOARD_W; x++) {
            sum += board_cell(x, y);
        }
    }
    return sum;
}

/* Start a job 1 game: clear the back, draw the whole frame (the chrome, the well, the HUD, HOLD and NEXT), and
 * reset the engine to a new game. The chrome is static, so it is drawn only here (and on a resume); after the
 * flip's replay both buffers carry it, and a later frame draws only what changed. */
static void start_game(void)
{
    (void)draw_fill(&scr, 0, 0, 640, 480, C_PANEL);

    game_init(&g, 1, T_SEED);
    (void)well_reset(&scr);   /* the board is empty: the well's bitmap is all-empty */
    (void)draw_frame_full(&scr, &g);   /* the chrome, the well, the HUD, HOLD and NEXT */
    over_rows = 0;
    over_done = 0;
    over_entered = 0;
    line_stop_drawn = 0;
    callout_frames = 0;
    callout[0] = 0;
    flash_frames = 0;
    flash_shift_done = 1;
    countdown_frames = 60 * 3;
    jobcard_frames = 0;
    cd_full = 1;   /* the job card erases the chrome; the countdown redraws the whole frame when it starts */
    (void)screen_flip(&scr);
}

/* The title: a plain backdrop with the title plate and name from the sheet. Drawn once. */
static void title_draw(void)
{
    unsigned char a[16];
    (void)draw_fill(&scr, 0, 0, 640, 480, C_PANEL);

    /* The 48 px plate, centred, with the STAX and ONE OFF beside it. */
    *(unsigned *)(a + 0) = scr.sheet;
    *(unsigned *)(a + 2) = PLATE48_X;
    *(unsigned *)(a + 4) = PLATE48_Y;
    *(unsigned *)(a + 6) = 0;
    *(unsigned *)(a + 8) = 24;
    *(unsigned *)(a + 10) = 200;
    *(unsigned *)(a + 12) = PLATE48_W;
    *(unsigned *)(a + 14) = PLATE48_H;
    (void)screen_draw(&scr, VOP_COPY, a, 16);

    *(unsigned *)(a + 2) = TITLE_STAX_X;
    *(unsigned *)(a + 4) = TITLE_STAX_Y;
    *(unsigned *)(a + 8) = 24 + PLATE48_W + 24;
    *(unsigned *)(a + 10) = 210;
    *(unsigned *)(a + 12) = TITLE_STAX_W;
    *(unsigned *)(a + 14) = TITLE_STAX_H;
    (void)screen_draw(&scr, VOP_COPY, a, 16);

    *(unsigned *)(a + 2) = TITLE_ONEOFF_X;
    *(unsigned *)(a + 4) = TITLE_ONEOFF_Y;
    *(unsigned *)(a + 8) = 24 + PLATE48_W + 24;
    *(unsigned *)(a + 10) = 176;
    *(unsigned *)(a + 12) = TITLE_ONEOFF_W;
    *(unsigned *)(a + 14) = TITLE_ONEOFF_H;
    (void)screen_draw(&scr, VOP_COPY, a, 16);

    (void)screen_text(&scr, 220, 300, C_LABEL, "PRESS START TO BEGIN");
}

/* The job card: a plain band with the job number and speed, over the backdrop. Drawn once. */
static void jobcard_draw(void)
{
    char b[8];
    int j;

    (void)draw_fill(&scr, 0, 0, 640, 480, C_PANEL);
    (void)draw_fill(&scr, 0, 340, 640, 92, C_WELL);
    (void)draw_fill(&scr, 0, 340, 640, 1, C_LINE);
    (void)draw_fill(&scr, 0, 431, 640, 1, C_LINE);

    j = (int)g.job;
    b[0] = 'J'; b[1] = 'O'; b[2] = 'B'; b[3] = ' ';
    b[4] = (char)('0' + j / 10);
    b[5] = (char)('0' + j % 10);
    b[6] = 0;
    (void)screen_text(&scr, 40, 374, C_ACCENT, b);
    (void)screen_text(&scr, 40, 400, C_TEXT, "READY");
    (void)screen_text(&scr, 240, 400, C_LABEL, "ANY KEY TO SKIP");
}

/* The callout text for the current clear. */
static void callout_text(void)
{
    int n = (int)g.clear_count;

    if (g.tspin && n >= 1) {
        if (n == 1)        strcpy(callout, "T-SPIN");
        else if (n == 2)   strcpy(callout, "T-SPIN DOUBLE");
        else if (n == 3)   strcpy(callout, "T-SPIN TRIPLE");
        else               strcpy(callout, "T-SPIN");
    } else if (n == 1) {
        strcpy(callout, "SINGLE");
    } else if (n == 2) {
        strcpy(callout, (g.events & EV_B2B) ? "DOUBLE B2B" : "DOUBLE");
    } else if (n == 3) {
        strcpy(callout, "TRIPLE");
    } else if (n == 4) {
        strcpy(callout, (g.events & EV_B2B) ? "QUAD B2B" : "QUAD");
    } else {
        callout[0] = 0;
    }
}

/* The playing state's drawing, for one engine step that just ran. */
static void frame_draw_play(void)
{
    if (g.state == 0) {
        /* A piece locked this frame: the board is post-clear, so rebuild the well's bitmap from it before the
         * frame's blit. The 200-copy rebuild is amortised to the lock, not every frame. */
        if (g.events & EV_LOCK)
            (void)well_rebuild(&scr);

        /* The well (one 160x320 blit of its bitmap, in every frame's list), then the frame's dynamic parts
         * only where they changed (the HUD and NEXT on a lock, HOLD on a hold). The chrome is not redrawn: the
         * flip's replay already put it on both buffers, so only what changed a frame is in the list. */
        (void)draw_well(&scr);
        (void)draw_frame(&scr, &g, g.events);

        /* The line-clear flash and row shift. */
        if (g.events & EV_CLEAR) {
            int i, n = (int)g.clear_count;
            flash_frames = 6;
            flash_shift_done = 0;
            for (i = 0; i < 4; i++) flash_rows[i] = -1;
            if (n > 4) n = 4;
            for (i = 0; i < n; i++) flash_rows[i] = i;
            callout_text();
            callout_frames = 60;
        }
        if (flash_frames > 0) {
            (void)draw_flash(&scr, flash_rows, (int)g.clear_count);
            flash_frames--;
            if (flash_frames == 0 && !flash_shift_done) {
                (void)draw_row_shift(&scr, flash_rows, (int)g.clear_count);
                flash_shift_done = 1;
            }
        }
        if (g.events & EV_TSPIN && !(g.events & EV_CLEAR)) {
            strcpy(callout, "T-SPIN");
            callout_frames = 60;
        }
        if (g.events & EV_COMBO) {
            int c = (int)g.combo, d;
            callout[0] = 'C'; callout[1] = 'O'; callout[2] = 'M'; callout[3] = 'B';
            callout[4] = 'O'; callout[5] = ' ';
            if (c < 10) { callout[6] = (char)('0' + c); d = 7; }
            else        { callout[6] = (char)('0' + c / 10); callout[7] = (char)('0' + c % 10); d = 8; }
            callout[d] = 0;
            callout_frames = 60;
        }
        if (callout_frames > 0 && callout[0]) {
            (void)draw_callout(&scr, callout);
            callout_frames--;
        }

        /* The piece and its ghost. */
        draw_sprites(&scr, &g, game_ghost_y(&g));
    } else if (g.state == 2) {
        /* Game over this frame: the well as-is (the grey is stamped into its bitmap by frame_over); the chrome
         * and the HUD/HOLD/NEXT are already on both buffers. */
        (void)draw_well(&scr);
    }
    (void)screen_flip(&scr);
}

/* One frame of the playing state: the input (already in g.eng), the engine step with catch-up, and the
 * frame's drawing. g.state is set by the engine. */
static void frame_playing(void)
{
    uint32_t held, pressed;
    int catch;

    /* Poll the input so the held and pressed masks are current for this frame (the engine step reads them). */
    input_poll(&g.eng);
    held = g.eng.held;
    pressed = engine_press_read(&g.eng);

    /* Quit (Esc) ends the game from play. */
    if (pressed & ACT_QUIT) {
        (void)screen_flip(&scr);
        exit_replay_or_normal();
    }

    /* The engine step. game_step reads g.eng.held and g.eng.pressed (engine_press_read cleared pressed, so
     * the held repeats still act; the press actions are already in held by engine_press). */
    game_step(&g, held, pressed);

    /* The catch-up: if real time says frames were missed, run game_step again with no new press (the press
     * actions are once, not per step), up to 3. The elapsed time is measured from the last flip's vsync
     * (recorded in screen.flip), not from this frame's start: the flip (the vid_layer's vsync) is the end of
     * the previous frame, so the time since it is the time the engine has had to run the current one. */
    for (catch = 0; catch < 3; catch++) {
        unsigned long now = tm_ms();
        if (now - scr.last_vsync < FRAME_MS) break;
        game_step(&g, held, 0u);
    }
    frame_draw_play();
}

/* One frame of the -T replay: exactly one engine step (no catch-up, no real time, no video flip), so the run
 * is deterministic and its final score and the board's sum are a stable golden. The display is not driven in -T:
 * it is a headless check, and skipping vid_vsync keeps the run independent of the emulator's frame timing. */
static void frame_playing_replay(void)
{
    uint32_t held = g.eng.held;
    uint32_t pressed = engine_press_read(&g.eng);
    game_step(&g, held, pressed);
}

/* The -T replay: start a game and play the fixed script for T_MAXFRAME frames. Headless (no video flip per
 * frame, so the run is independent of the emulator's timing). The caller prints the exit line and closes. */
static void run_replay(void)
{
    unsigned f;

    start_game();
    printf("stax: ready\n");
    for (f = 0; f < T_MAXFRAME; f++) {
        unsigned a = TSCRIPT[f];
        if (a != T_NONE) {
            /* Feed the press into the engine (the held moves are held for one frame, released next). */
            switch (a) {
            case T_RIGHT: engine_press(&g.eng, ACT_RIGHT); break;
            case T_LEFT:  engine_press(&g.eng, ACT_LEFT);  break;
            case T_DOWN:  engine_press(&g.eng, ACT_DOWN);  break;
            case T_HARD:  engine_press(&g.eng, ACT_HARD);  break;
            case T_ROT:   engine_press(&g.eng, ACT_ROT_CW);break;
            default: break;
            }
        }
        /* Release the moves held last frame (so a held move is one frame each). */
        if (f > 0) {
            unsigned p = TSCRIPT[f - 1];
            if (p == T_RIGHT || p == T_LEFT || p == T_DOWN) {
                uint32_t act = p == T_RIGHT ? ACT_RIGHT : (p == T_LEFT ? ACT_LEFT : ACT_DOWN);
                engine_release(&g.eng, act);
            }
        }
        frame_playing_replay();
        if (g.state == 2) break;   /* game over: the replay ends */
    }
}

/* One frame of the pause: the well blanked, HOLD and NEXT cleared, the sprites hidden (once), then
 * RESUME/RESTART/QUIT are read. */
static void frame_paused(void)
{
    uint32_t pressed;

    input_poll(&g.eng);
    pressed = engine_press_read(&g.eng);

    /* The paused well (blanked to the backdrop, HOLD and NEXT cleared) every frame. The chrome is not redrawn:
     * it is static and already on both buffers from the last play frame's replay. */
    (void)draw_pause(&scr);
    {
        int i;
        for (i = 0; i < 8; i++) screen_sprite(&scr, (unsigned)i, 0, 0, 0, 0, 0);
    }

    if (pressed & ACT_QUIT) {
        (void)screen_flip(&scr);
        exit_replay_or_normal();
    } else if (pressed & ACT_PAUSE) {
        /* Resume: the well's bitmap was blanked by the pause; rebuild it from the board, and redraw the whole
         * frame (the chrome, the well, the HUD, HOLD and NEXT) so the stack and the panels are back for the
         * countdown and the play that follows. */
        (void)well_rebuild(&scr);
        (void)draw_frame_full(&scr, &g);
        g.state = 0;
        countdown_frames = 60 * 3;
        cd_full = 0;   /* the full frame is already drawn; the countdown needs only the well and the number */
        (void)screen_flip(&scr);
        return;
    }
    (void)screen_flip(&scr);
}

/* One frame of the countdown: 3-2-1 over the well, 60 frames each. The piece is frozen. */
static void frame_countdown(void)
{
    char b[2];
    int n;

    /* The countdown's first frame (after the job card, which erased the chrome) redraws the whole frame; the
     * later frames draw only the well (one 160x320 blit, in every frame's list) and the number. The frozen
     * piece and its ghost are sprites (not in the list). */
    if (cd_full) {
        cd_full = 0;
        (void)draw_frame_full(&scr, &g);
    } else {
        (void)draw_well(&scr);
    }
    draw_sprites(&scr, &g, game_ghost_y(&g));
    if (countdown_frames > 0) {
        n = (countdown_frames - 1) / 60 + 1;   /* 3, 2, 1 */
        b[0] = (char)('0' + n);
        b[1] = 0;
        (void)screen_text(&scr, 300, 200, C_ACCENT, b);
        countdown_frames--;
    }
    (void)screen_flip(&scr);
}

/* One frame of the job card: the band, 120 frames, any key skips. */
static void frame_jobcard(void)
{
    static int started = 0;
    uint32_t pressed;

    if (!started) {
        started = 1;
        jobcard_frames = 120;
    }
    jobcard_draw();   /* every frame (the flip clears the list, so a once-drawn card is lost) */
    input_poll(&g.eng);
    pressed = engine_press_read(&g.eng);
    if (pressed) jobcard_frames = 0;   /* any key skips */
    else if (jobcard_frames > 0) jobcard_frames--;
    (void)screen_flip(&scr);
}

/* One frame of game over: the stack turns grey a row every 2 frames from the bottom, then the LINE STOP box. */
static void frame_over(void)
{
    static int tick = 0;
    uint32_t pressed;

    if (!over_entered) {
        /* The first over frame: the board is full and unchanged; rebuild the well's bitmap from it (the grey
         * rows are stamped over it as the animation runs), and start the grey animation. */
        over_entered = 1;
        over_rows = 0;
        over_done = 0;
        line_stop_drawn = 0;
        tick = 0;
        (void)well_rebuild(&scr);
    }

    input_poll(&g.eng);
    pressed = engine_press_read(&g.eng);

    /* One grey row every 2 frames, from the bottom up: stamp only the newly greyed row into the well's bitmap
     * (idempotent, so a re-stamp is harmless, but stamping the one new row a frame keeps the over cheap). */
    if (!over_done) {
        tick++;
        if (tick >= 2) {
            tick = 0;
            if (over_rows < 20) {
                (void)draw_over_row(&scr, over_rows);
                over_rows++;
            }
            if (over_rows >= 20) over_done = 1;
        }
    }

    /* The over frame: the well (one 160x320 blit of its bitmap, showing the greyed rows) in every frame's
     * list, and the LINE STOP box once when the grey is done. The chrome, the HUD, HOLD and NEXT are static
     * and already on both buffers. */
    (void)draw_well(&scr);
    if (over_done && !line_stop_drawn) {
        line_stop_drawn = 1;
        (void)draw_line_stop(&scr, &g);
    }

    if (over_done && (pressed & ACT_QUIT)) {
        (void)screen_flip(&scr);
        exit_replay_or_normal();
    }
    if (over_done && (pressed & ACT_RIGHT)) {
        /* Restart: back to the title's job 1 game. */
        (void)screen_flip(&scr);
        start_game();
        return;
    }
    (void)screen_flip(&scr);
}

/* The exit: the -T line or the normal line, then return to the shell. */
static void exit_replay_or_normal(void)
{
    if (replay) {
        printf("stax: -T score %lu sum %lu\n", (unsigned long)g.score, board_sum());
    } else {
        printf("stax: ended, score %lu\n", (unsigned long)g.score);
    }
    in_close();
    vid_close();
    os_exit(0);
}

/* The -T is selected by which binary runs (STAX-T is built with -DSTAX_T=1), not by a command line: the
 * emulator's usb and oo2-mkcard --run do not pass a command line to proc_args, so an argument-based -T could
 * never be seen. The normal STAX still honours a -T arg if one is ever supplied. */
#ifndef STAX_T
#define STAX_T 0
#endif

int main(void)
{
    struct vid_info vi;
    unsigned e;
    int have_vid = 0;
    const char *args;

    replay = STAX_T;
    args = proc_args();
    if (args && args[0] == '-' && args[1] == 'T') replay = 1;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) fatal(0, "no video card");
    e = vid_open();
    if (e) fatal(0, e == E_BUSY ? "display held" : "video error");
    have_vid = 1;

    e = screen_init(&scr);
    if (e) fatal(have_vid, "screen init");

    e = input_open();
    if (e) fatal(have_vid, e == E_BUSY ? "keyboard held" : "input error");

    if (replay) {
        /* -T: start a game and play the fixed script for T_MAXFRAME frames, then the exit line. */
        run_replay();
        exit_replay_or_normal();
    }

    printf("stax: ready\n");
    title_draw();
    (void)screen_flip(&scr);

    {
        int state = ST_TITLE;
        while (state >= 0) {   /* state never goes negative; the loop's exits are os_exit */
            switch (state) {
            case ST_TITLE: {
                uint32_t p;
                input_poll(&g.eng);
                p = engine_press_read(&g.eng);
                title_draw();   /* re-drawn each frame: the flip replays the list onto the new back, so a
                                   once-drawn title would be lost after the second flip (both buffers converge). */
                (void)screen_flip(&scr);
                if (p & (ACT_RIGHT | ACT_HARD)) {
                    start_game();   /* the engine init and the whole frame's first draw, so the game plays */
                    state = ST_JOBCARD;
                } else if (p & ACT_QUIT) exit_replay_or_normal();
                break;
            }
            case ST_JOBCARD: {
                frame_jobcard();
                if (jobcard_frames <= 0) {
                    g.state = 0;
                    state = ST_COUNTDOWN;
                }
                break;
            }
            case ST_COUNTDOWN:
                frame_countdown();
                if (countdown_frames <= 0) {
                    state = ST_PLAYING;
                }
                break;
            case ST_PLAYING:
                frame_playing();
                if (g.state == 1)      state = ST_PAUSED;
                else if (g.state == 2) state = ST_OVER;
                break;
            case ST_PAUSED:
                frame_paused();
                if (g.state == 0) state = ST_COUNTDOWN;   /* resumed */
                break;
            case ST_OVER:
                frame_over();
                break;
            }
        }
    }
    return 0;
}
