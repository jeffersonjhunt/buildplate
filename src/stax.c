/* stax.c: STAX for the OO-2, a falling-block game in C with the OO-2 SDK.
 *
 * The state machine (title, settings, job card, countdown, playing, paused, game over), the main loop, and the -T built-in
 * replay. A frame reads the input, steps the engine (more than once if real time says frames were missed), draws
 * what changed to the back buffer, and flips: the flip waits for the vertical blank, so the loop runs at 60 Hz.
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
#include "menu.h"
#include "settings.h"
#include "sheet.h"
#include "sound.h"

/* The states (the spec's flow). */
enum {
    ST_TITLE = 0,
    ST_SETTINGS,
    ST_JOBCARD,
    ST_COUNTDOWN,
    ST_PLAYING,
    ST_PAUSED,
    ST_OVER,
};

/* Two test builds of this file (the Makefile): STAX-T runs the -T replay, STAX-S is the game with a fixed seed. The
 * emulator's usb and oo2-mkcard --run pass no command line, so the binary selects them, not an argument. */
#ifndef STAX_T
#define STAX_T 0
#endif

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
 * left, down) are pressed for one frame and released the next, so each is one press. A fixed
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

static int state;                   /* ST_ */
static int entered;                 /* the state's first frame has been drawn */
static int replay;                  /* 1 when running -T */
static int frames_left;             /* the job card's and the countdown's */
static int job_change;              /* a new job: its card comes when the clear's flash is over */
static int pause_due;               /* pause was pressed as the job changed: it comes after the card */
static int from;                    /* the settings were opened from here: ST_TITLE or ST_PAUSED */
static int back;                    /* and this is the way back from them */
static unsigned first_job = 1;      /* the title's choice */
static int resuming;                /* the countdown is a resume's, not a new game's */
static int callout_left;            /* frames left on the callout, 0 when none shows */
static int over_rows;               /* game over: the rows greyed so far */
static int over_tick;

/* The catch-up's clock: real time not yet played, in thirds of a millisecond (a 60 Hz frame is 50 of them). */
#define FRAME_THIRDS 50
#define MAX_EXTRA    3
static unsigned long clock_last;
static long          clock_owed;

static void enter(int st)
{
    state = st;
    entered = 0;
}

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

/* A game's end, however it came: its score, if it is the best. The write stops the loop for up to a second. */
static void keep_score(void)
{
    if (g.score > hiscore) hiscore_save(g.score);
}

/* The end: the -T line or the normal line, then back to the shell. */
static void quit(void)
{
    if (replay) {
        printf("stax: -T score %lu sum %lu\n", (unsigned long)g.score, board_sum());
    } else {
        unsigned long n = 0;
        unsigned i;
        keep_score();
        for (i = 0; i < SFX_N; i++) n += sound_effects[i];
#ifdef STAX_SEED
        /* The test build: how many of each effect, in sfx.h's order. */
        printf("stax: sfx");
        for (i = 0; i < SFX_N; i++) printf(" %u", sound_effects[i]);
        printf("\n");
#endif
        printf("stax: ended, score %lu, effects %lu, refused %u, tunes %u\n", (unsigned long)g.score, n, sound_refused,
               sound_tunes);
    }
    sound_close();
    in_close();
    vid_close();
    os_exit(0);
}

/* The keys pressed since the last frame. */
static uint32_t read_keys(void)
{
    input_poll(&g.eng);
    return engine_press_read(&g.eng);
}

/* A new game's seed: the clock mixed with the moment Start was pressed. The two are close, so the key's time is
 * spread over the word first. game_init makes a 0 nonzero. */
static unsigned short new_seed(void)
{
#ifdef STAX_SEED
    return STAX_SEED;
#else
    return (unsigned short)((tm_ms() & 0xFFFFuL) ^ ((input_time * 40503uL) & 0xFFFFuL));
#endif
}

/* ---- Title ---- */

static void frame_title(void)
{
    uint32_t pressed = read_keys();
    int show = SHOW_NO;

    if (!entered) {
        entered = 1;
        show = back ? SHOW_AGAIN : SHOW_FIRST;
        if (!back) sound_stop();
        draw_sprites_hide(&scr);
        if (screen_load(&scr, "TITLE.SCR")) {
            in_close();
            screen_fatal("can't load ", "TITLE.SCR");
        }
        if (!back) sound_any();
        back = 0;
    }
    switch (menu_title(&scr, show, pressed, &first_job)) {
    case MENU_QUIT:
        quit();
    case MENU_SETTINGS:
        from = ST_TITLE;
        enter(ST_SETTINGS);
        break;
    case MENU_START:
        game_init(&g, first_job, new_seed());
        g.das = set.das;
        g.arr = set.arr;
        draw_set_hi(hiscore);
        draw_set_keys(menu_play_keys());
        resuming = 0;
        job_change = 0;
        pause_due = 0;
        sound_stop();
        enter(ST_JOBCARD);
        break;
    }
}

/* ---- Settings, from the title or the pause: over the grid horizon's dimmed picture, or the job's ---- */

static const char *job_file(const char *what, unsigned job);

/* What is behind play and the pause: the job's dimmed picture, or plain if the player would rather. */
static void load_backdrop(unsigned job)
{
    if (set.backdrops) (void)screen_load(&scr, job_file("BG", job));
    else screen_plain(&scr);
}

static void frame_settings(void)
{
    static struct settings before;
    uint32_t pressed = read_keys();
    int show = SHOW_NO;

    if (!entered) {
        entered = 1;
        show = SHOW_FIRST;
        before = set;
        if (from == ST_TITLE) {
            draw_set_hi(hiscore);
            (void)screen_load(&scr, job_file("BG", 9));
        }
    }
    if (menu_settings(&scr, show, pressed) != MENU_BACK) return;
    if (memcmp(&before, &set, sizeof set)) settings_save();
    if (from == ST_PAUSED) {
        g.das = set.das;
        g.arr = set.arr;
        draw_set_keys(menu_play_keys());
        if (before.backdrops != set.backdrops) load_backdrop(g.job > 10 ? 10 : g.job);
    }
    input_let_go(&g.eng);               /* a key down now may have been another action's */
    back = 1;
    enter(from);
}

/* ---- Job card: the job's picture at full brightness with its band, for 120 frames or until a key. It stands at a
 * game's start and at each new job to the 10th. While it shows, the dimmed picture play has behind it is loaded; a
 * load stops the loop (about 45 frames), so the card's time is the clock's, and a key pressed meanwhile counts after
 * it ---- */

#define CARD_MS 2000uL

/* "CARD05.SCR" from "CARD" and 5. */
static const char *job_file(const char *what, unsigned job)
{
    static char name[16];
    char nn[3];
    nn[0] = (char)('0' + job / 10);
    nn[1] = (char)('0' + job % 10);
    nn[2] = 0;
    strcpy(name, what);
    strcat(name, nn);
    strcat(name, ".SCR");
    return name;
}

static void frame_jobcard(void)
{
    static int loaded;
    static unsigned long since;
    uint32_t pressed = read_keys();
    unsigned job = g.job > 10 ? 10 : g.job;

    if (!entered) {
        entered = 1;
        loaded = 0;
        draw_sprites_hide(&scr);
        if (g.lines > 0) {
            /* Now, not at the frame's end: it fills the card's load, and the new song starts after that. */
            sound_effect(SFX_NEW_JOB);
            sound_frame();
        }
        if (screen_load(&scr, job_file("CARD", job)) == 0) {
            (void)draw_backdrop(&scr, 0, 0, 640, 480);
        } else {
            /* No picture: a plain card that says which job it is. */
            char b[7];
            strcpy(b, "JOB 00");
            b[4] = (char)('0' + job / 10);
            b[5] = (char)('0' + job % 10);
            (void)draw_backdrop(&scr, 0, 0, 640, 480);
            (void)screen_text(&scr, 40, 374, C_VALUE, b);
        }
        return;
    }
    if (!loaded) {
        /* The card is up. A key pressed before it was is not for it; but pause, at a change of job, is for the game. */
        if (pressed & ACT_PAUSE && g.lines > 0) pause_due = 1;
        loaded = 1;
        since = tm_ms();
        sound_job(job);
        load_backdrop(job);
        return;
    }
    if (pressed & ACT_ANY || tm_ms() - since >= CARD_MS) {
        if (pause_due) g.state = 1;
        enter(pause_due ? ST_PAUSED : ST_COUNTDOWN);
    }
}

/* The play screen as the game stands. */
static void draw_play(void)
{
    callout_left = 0;
    well_rebuild(&scr);
    (void)draw_frame_full(&scr, &g);
    draw_sprites(&scr, &g, game_ghost_y(&g), set.ghost);
}

/* ---- Countdown: 3-2-1 over the well, 60 frames each, the piece frozen. A new game's shows the first piece; a
 * resume's keeps what pause hid, so a pause is not a free look at the stack ---- */

static void frame_countdown(void)
{
    char b[2];

    /* Keys pressed now are not the game's; one still held when play starts is. */
    (void)read_keys();

    if (!entered) {
        entered = 1;
        frames_left = 60 * 3;
        if (resuming) (void)draw_resume(&scr, &g);
        else draw_play();
    }
    if (frames_left <= 0) {
        if (resuming) draw_play();
        sound_effect(SFX_GO);
        enter(ST_PLAYING);
        return;
    }
    if (frames_left % 60 == 0) {
        if (resuming) (void)draw_well_empty(&scr);
        else (void)draw_well(&scr);
        b[0] = (char)('0' + frames_left / 60);
        b[1] = 0;
        (void)screen_text(&scr, 312, 200, C_VALUE, b);
        sound_effect(SFX_COUNT);
    }
    frames_left--;
}

/* ---- Playing ---- */

/* The callout for a lock: what was cleared, and what it earned. */
static void callout(void)
{
    static const char *const names[5] = { "", "SINGLE", "DOUBLE", "TRIPLE", "QUAD" };
    char combo[10];
    const char *line1, *line2 = "";
    int n = (int)g.clear_count;

    if (g.tspin) {
        line1 = "T-SPIN";
        line2 = names[n];
    } else {
        line1 = names[n];
    }
    if (g.events & EV_B2B) {
        line2 = "B2B";
    } else if (g.events & EV_COMBO && !g.tspin) {
        int c = g.combo > 99 ? 99 : g.combo, i = 6;
        strcpy(combo, "COMBO ");
        if (c > 9) combo[i++] = (char)('0' + c / 10);
        combo[i++] = (char)('0' + c % 10);
        combo[i] = 0;
        line2 = combo;
    }
    (void)draw_callout(&scr, line1, line2);
    callout_left = 60;
}

/* Once a frame while a callout may be up: after its second, it goes. */
static void callout_tick(void)
{
    if (callout_left > 0 && --callout_left == 0) (void)draw_callout_clear(&scr);
}

/* The step's effect: what it did that matters most. */
static void step_effect(void)
{
    static const unsigned char clears[5] = { SFX_LOCK, SFX_SINGLE, SFX_DOUBLE, SFX_TRIPLE, SFX_QUAD };
    uint32_t ev = g.events;

    if (ev & EV_GAMEOVER)    sound_effect(SFX_LINE_STOP);
    else if (ev & EV_TSPIN)  sound_effect(SFX_T_SPIN);
    else if (ev & EV_CLEAR)  sound_effect(clears[g.clear_count]);
    else if (ev & EV_HARD)   sound_effect(SFX_HARD_DROP);
    else if (ev & EV_LOCK)   sound_effect(SFX_LOCK);
    else if (ev & EV_HOLD)   sound_effect(SFX_HOLD);
    else if (ev & EV_ROTATE) sound_effect(SFX_ROTATE);
    else if (ev & EV_SHIFT)  sound_effect(SFX_MOVE);
}

/* One engine step, and what its events mean for the well, the callout and the sound. Returns the events. */
static uint32_t step(uint32_t held, uint32_t pressed)
{
    game_step(&g, held, pressed);
    if (g.events & EV_LOCK) well_lock(&scr, &g);
    if (g.events & (EV_CLEAR | EV_TSPIN)) callout();
    step_effect();
    return g.events;
}

static void frame_playing(void)
{
    uint32_t pressed = read_keys();
    uint32_t held = g.eng.held;
    uint32_t events;
    unsigned long now = tm_ms();
    int extra;

    if (!entered) {
        entered = 1;
        clock_last = now;
        clock_owed = FRAME_THIRDS;
    }
    callout_tick();
    well_tick(&scr);

    /* A new job: the game stands still while the rows that made it flash and fall; then the card. */
    if (job_change) {
        if (pressed & ACT_PAUSE) pause_due = 1;
        (void)draw_well(&scr);
        if (!well_flashing()) {
            job_change = 0;
            resuming = 0;
            enter(ST_JOBCARD);
        }
        return;
    }

    /* One step a frame, and one more for each whole frame real time is ahead by, up to MAX_EXTRA. The extra steps
     * see the keys held, not the presses, which count once. What is still owed after that is dropped. */
    clock_owed += (long)(now - clock_last) * 3;
    clock_last = now;
    events = step(held, pressed);
    clock_owed -= FRAME_THIRDS;
    for (extra = 0; extra < MAX_EXTRA && clock_owed >= 2 * FRAME_THIRDS && g.state == 0 && !(events & EV_NEWJOB);
         extra++) {
        events |= step(held, 0);
        clock_owed -= FRAME_THIRDS;
    }
    if (clock_owed >= 2 * FRAME_THIRDS) clock_owed = FRAME_THIRDS;
    if (clock_owed < 0) clock_owed = 0;

    if (g.state == 1) {
        enter(ST_PAUSED);
        return;
    }
    (void)draw_well(&scr);
    (void)draw_frame(&scr, &g, events);
    if (g.state == 2) {
        draw_sprites_hide(&scr);
        sound_stop();
        enter(ST_OVER);
        return;
    }
    /* The pictures and songs are ten; overtime keeps the tenth job's. */
    if (events & EV_NEWJOB && g.job <= 10) {
        job_change = 1;
        draw_sprites_hide(&scr);
        return;
    }
    draw_sprites(&scr, &g, game_ghost_y(&g), set.ghost);
}

/* ---- Paused ---- */

/* The game given up, or over: to the title. */
static void restart(void)
{
    sound_stop();
    keep_score();
    enter(ST_TITLE);
}

static void frame_paused(void)
{
    uint32_t pressed = read_keys();
    int show = SHOW_NO;

    if (!entered) {
        entered = 1;
        show = back ? SHOW_AGAIN : SHOW_FIRST;
        back = 0;
        pause_due = 0;
        draw_sprites_hide(&scr);
    }
    switch (menu_pause(&scr, show, pressed)) {
    case MENU_QUIT:
        quit();
    case MENU_RESTART:
        restart();
        break;
    case MENU_SETTINGS:
        from = ST_PAUSED;
        enter(ST_SETTINGS);
        break;
    case MENU_RESUME:
        g.state = 0;
        resuming = 1;
        enter(ST_COUNTDOWN);
        break;
    }
}

/* ---- Game over: the stack greys a row every 2 frames from the bottom, then the LINE STOP box ---- */

static void frame_over(void)
{
    uint32_t pressed = read_keys();

    callout_tick();
    if (!entered) {
        entered = 1;
        over_rows = 0;
        over_tick = 0;
        well_rebuild(&scr);
        (void)draw_well(&scr);
    } else if (over_rows < 21) {
        if (++over_tick >= 2) {
            over_tick = 0;
            well_grey_row(&scr, over_rows++);
            (void)draw_well(&scr);
            if (over_rows == 21) (void)draw_line_stop(&scr, &g, g.score > hiscore);
        }
    } else {
        keep_score();                   /* the box is up */
    }
    if (over_rows < 21) return;         /* not before it is: a late tap may be R or Q */
    if (pressed & ACT_QUIT) quit();
    if (pressed & (ACT_RESTART | MK_START)) {
        sound_effect(SFX_MENU_SELECT);
        restart();
    }
}

/* ---- The -T replay: the fixed script, one engine step a frame, with no real time and no drawing, so its final score
 * and the board's sum are a stable golden ---- */

static void run_replay(void)
{
    static const uint32_t act[6] = { 0, ACT_RIGHT, ACT_LEFT, ACT_HARD, ACT_DOWN, ACT_ROT_CW };
    unsigned f, p;
    uint32_t pressed;

    game_init(&g, 1, T_SEED);
    printf("stax: ready\n");
    for (f = 0; f < T_MAXFRAME && g.state != 2; f++) {
        if (TSCRIPT[f] != T_NONE) engine_press(&g.eng, act[TSCRIPT[f]]);
        /* Release the move held last frame (so a held move is one frame each). */
        p = f > 0 ? TSCRIPT[f - 1] : T_NONE;
        if (p == T_RIGHT || p == T_LEFT || p == T_DOWN) engine_release(&g.eng, act[p]);
        pressed = engine_press_read(&g.eng);
        game_step(&g, g.eng.held, pressed);
    }
}

int main(void)
{
    struct vid_info vi;
    unsigned e;
    const char *args;

    replay = STAX_T;
    args = proc_args();
    if (args && args[0] == '-' && args[1] == 'T') replay = 1;

    vi.len = sizeof vi;
    e = vid_info(&vi);
    if (e) fatal(0, "no video card");
    e = vid_open();
    if (e) fatal(0, e == E_BUSY ? "display held" : "video error");

    e = screen_init(&scr);
    if (e) fatal(1, "screen init");
    draw_init(&scr);

    e = input_open(!replay && sound_open());
    if (e) fatal(1, e == E_BUSY ? "keyboard held" : "input error");

    if (replay) {
        run_replay();
        quit();
    }

    settings_load();
    sound_set(&set);
    printf("stax: ready\n");
    enter(ST_TITLE);
    for (;;) {
        switch (state) {
        case ST_TITLE:     frame_title(); break;
        case ST_SETTINGS:  frame_settings(); break;
        case ST_JOBCARD:   frame_jobcard(); break;
        case ST_COUNTDOWN: frame_countdown(); break;
        case ST_PLAYING:   frame_playing(); break;
        case ST_PAUSED:    frame_paused(); break;
        default:           frame_over(); break;
        }
        sound_frame();
        (void)screen_flip(&scr);
    }
}
