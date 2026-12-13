/* engine/game.c: B4+B5 — movement, gravity, lock delay, hold, line clears,
 * scoring (T-spin, B2B, combo), jobs, overtime, game over.
 *
 * game_step runs exactly one 60 Hz frame: input, then gravity, then the lock delay.
 * No OODOS calls, no milliseconds — the main loop converts time to frames and calls
 * game_step once per frame due.
 *
 * MIT licence: see TRADEMARKS.md.
 */
#include "engine.h"
#include "gravity.h"

/* Event bits, set by game_step, read by render/sound. */
enum {
    EV_SHIFT    = 1u << 0,
    EV_ROTATE   = 1u << 1,
    EV_HARD     = 1u << 2,
    EV_LOCK     = 1u << 3,
    EV_HOLD     = 1u << 4,
    EV_CLEAR    = 1u << 5,
    EV_SPAWN    = 1u << 6,
    EV_TSPIN    = 1u << 7,
    EV_B2B      = 1u << 8,
    EV_COMBO    = 1u << 9,
    EV_NEWJOB   = 1u << 10,
    EV_GAMEOVER = 1u << 11,
};

/* gravity_for: the job's speed as 16.16 fixed-point rows per frame.
 * Zero-based table, clamped to job 10 for overtime. */
static uint32_t gravity_for(unsigned char job)
{
    unsigned char idx;
    if (job < 1) job = 1;
    if (job > 10) job = 10;
    idx = job - 1;
    return GRAVITY[idx];
}

/* score_add: add points to the score, saturating at 99,999,999. */
static void score_add(struct game *g, uint32_t pts)
{
    if (g->score > SCORE_MAX - pts) {
        g->score = SCORE_MAX;
    } else {
        g->score += pts;
    }
}

/* queue_next: shift the queue left and append the next piece from the bag. */
static void queue_next(struct game *g)
{
    int i;
    for (i = 0; i < 4; i++) {
        g->queue[i] = g->queue[i + 1];
    }
    g->queue[4] = bag_next(&g->rng, g->bag, &g->bag_left);
}

/* spawn: place the active piece at the spawn position. */
static void spawn(struct game *g, unsigned char type)
{
    int min_dy = 99;
    int i;

    g->type = type;
    g->rot = ROT_0;
    g->px = 3;
    g->grav_acc = 0;
    g->lock_timer = 0;
    g->lock_resets = 0;
    g->hold_used = 0;
    g->last_was_rot = 0;

    for (i = 0; i < 4; i++) {
        if (SHAPES[type][ROT_0][i].dy < min_dy)
            min_dy = SHAPES[type][ROT_0][i].dy;
    }
    g->py = 20 - min_dy;
    g->lowest_y = g->py;

    if (!board_collides(type, ROT_0, g->px, g->py - 1)) {
        g->py--;
        g->lowest_y = g->py;
    }
}

/* game_init: set up a new game at the given job (1-10). */
void game_init(struct game *g, unsigned char job, unsigned short rng_seed)
{
    engine_init(&g->eng);
    g->job = job;
    g->grav_acc = 0;
    g->lock_timer = 0;
    g->lock_resets = 0;
    g->hold_type = 0;
    g->hold_used = 0;
    g->rng = rng_seed ? rng_seed : 1;
    g->score = 0;
    g->lines = 0;
    g->state = 0;
    g->events = 0;
    g->bag_left = 0;
    g->last_was_rot = 0;
    g->b2b = 0;
    g->combo = -1;
    g->lock_frames = LOCK_FRAMES;
    g->clear_count = 0;
    g->tspin = 0;

    board_clear();
    g->bag_left = 0;

    {
        int i;
        for (i = 0; i < 5; i++) {
            g->queue[i] = bag_next(&g->rng, g->bag, &g->bag_left);
        }
    }

    spawn(g, g->queue[0]);
    queue_next(g);
    g->events = EV_SPAWN;
}

/* can_move_down: can the piece move down one row? */
static int can_move_down(struct game *g)
{
    return !board_collides(g->type, g->rot, g->px, g->py - 1);
}

/* move_down: move the piece down one row. Returns 1 if it moved, 0 if blocked. */
static int move_down(struct game *g)
{
    if (!can_move_down(g)) return 0;
    g->py--;
    if (g->py < g->lowest_y) {
        g->lowest_y = g->py;
        g->lock_resets = 0;
        g->lock_timer = 0;
    }
    return 1;
}

/* game_shift: move left or right. Returns 1 if the piece moved. */
int game_shift(struct game *g, int dir)
{
    int nx = g->px + dir;
    if (board_collides(g->type, g->rot, nx, g->py))
        return 0;
    g->px = nx;
    g->last_was_rot = 0;
    g->events |= EV_SHIFT;
    if (g->lock_timer > 0 && g->lock_resets < LOCK_MAX_RESETS) {
        g->lock_timer = g->lock_frames;
        g->lock_resets++;
    }
    return 1;
}

/* game_rotate: rotate CW, CCW, or 180°. Returns 1 if the rotation succeeded. */
int game_rotate(struct game *g, int dir)
{
    int from, to, k;

    if (dir == 0) {
        to = (g->rot + 2) & 3;
        if (srs_kick_180(g->type, g->rot, g->px, g->py) < 0)
            return 0;
        g->rot = to;
    } else {
        from = g->rot;
        to = dir > 0 ? (from + 1) & 3 : (from + 3) & 3;
        k = srs_kick(g->type, from, to, g->px, g->py);
        if (k < 0)
            return 0;
        g->rot = to;
        {
            int idx = from * 4 + to;
            if (g->type == PT_I) {
                g->px += KICK_I[idx][k].dx;
                g->py += KICK_I[idx][k].dy;
            } else {
                g->px += KICK_JLSTZ[idx][k].dx;
                g->py += KICK_JLSTZ[idx][k].dy;
            }
        }
    }

    if (g->py < g->lowest_y) {
        g->lowest_y = g->py;
        g->lock_resets = 0;
        g->lock_timer = 0;
    }

    g->last_was_rot = 1;
    g->events |= EV_ROTATE;
    if (g->lock_timer > 0 && g->lock_resets < LOCK_MAX_RESETS) {
        g->lock_timer = g->lock_frames;
        g->lock_resets++;
    }
    return 1;
}

/* game_soft_drop: move down one row at 20x gravity. Awards 1 point per row. */
int game_soft_drop(struct game *g)
{
    uint32_t speed = gravity_for(g->job) * 20;
    if (speed < 65536) speed = 65536;
    g->grav_acc += speed;
    {
        int rows = 0;
        while (g->grav_acc >= 65536) {
            if (!move_down(g)) break;
            rows++;
            g->grav_acc -= 65536;
        }
        if (rows > 0) {
            score_add(g, (uint32_t)rows);
            return 1;
        }
    }
    return 0;
}

/* game_hard_drop: move to the lowest valid position and lock immediately. */
void game_hard_drop(struct game *g)
{
    int rows = 0;
    while (can_move_down(g)) {
        g->py--;
        rows++;
    }
    if (rows > 0) {
        score_add(g, (uint32_t)rows * 2);
    }
    g->events |= EV_HARD;
    game_lock(g);
}

/* game_hold: swap the active piece with the held piece. */
int game_hold(struct game *g)
{
    unsigned char tmp;
    if (g->hold_used) return 0;

    if (g->hold_type == 0) {
        g->hold_type = g->type;
        spawn(g, g->queue[0]);
        queue_next(g);
    } else {
        tmp = g->hold_type;
        g->hold_type = g->type;
        spawn(g, tmp);
    }
    g->hold_used = 1;
    g->events |= EV_HOLD;
    if (board_collides(g->type, g->rot, g->px, g->py)) {
        g->state = 2;
        g->events |= EV_GAMEOVER;
    }
    return 1;
}

/* B5: T-spin detection using the 3-corner rule.
 * The T's 3x3 box center is at (px+1, py+1). The 4 diagonal corners are
 * (px, py), (px+2, py), (px, py+2), (px+2, py+2) in board coords.
 * Walls and floor count as occupied. 3+ occupied corners = T-spin. */
static int tspin_detect(struct game *g)
{
    int cx, cy;
    int corners;
    static const int cdx[4] = {0, 2, 0, 2};
    static const int cdy[4] = {0, 0, 2, 2};
    int i;

    if (!g->last_was_rot || g->type != PT_T) return 0;

    cx = g->px + 1;
    cy = g->py + 1;
    corners = 0;
    for (i = 0; i < 4; i++) {
        int nx = cx + cdx[i] - 1;
        int ny = cy + cdy[i] - 1;
        /* wall or floor counts as occupied */
        if (nx < 0 || nx >= (int)BOARD_W || ny < 0 || ny >= (int)BOARD_H) {
            corners++;
        } else if (board_cell(nx, ny) != 0) {
            corners++;
        }
    }
    return corners >= 3 ? 1 : 0;
}

/* B5: the base points for a line clear.
 * clear: 1-4 lines, 0 for a T-spin with no lines.
 * tspin: 1 if it's a T-spin. */
static uint32_t clear_base(int clear, int tspin)
{
    static const uint32_t ts[4] = {400, 800, 1200, 1600};
    static const uint32_t nm[5] = {0, 100, 300, 500, 800};
    if (tspin) {
        return ts[clear];
    }
    return nm[clear];
}

/* B5: back-to-back bonus values for difficult clears.
 * Difficult = quad or T-spin with >= 1 line.
 * B2B quad=1200, B2B T-spin single=1200, B2B T-spin double=1800, B2B T-spin triple=2400. */
static uint32_t b2b_value(int clear, int tspin)
{
    static const uint32_t ts[4] = {0, 1200, 1800, 2400};
    if (tspin) {
        return ts[clear];
    }
    return 1200;
}

/* B5: is this a "difficult" clear for B2B purposes?
 * Quad or T-spin with at least 1 line. */
static int is_difficult(int clear, int tspin)
{
    if (clear == 4) return 1;
    if (tspin && clear >= 1) return 1;
    return 0;
}

/* B5: lock delay for the current job/line count.
 * Overtime: every 10 lines past job 10, lock delay shrinks by 2, floor 12.
 * Invariant: g->lines >= (g->job - 1) * LINES_PER_JOB (holds because job only
 * advances when lines crosses a multiple of LINES_PER_JOB). */
unsigned char lock_delay_for(struct game *g)
{
    unsigned char lf = LOCK_FRAMES;
    if (g->job > 10) {
        unsigned short ot_lines = (unsigned short)(g->lines - 100);
        unsigned short reductions = ot_lines / LINES_PER_JOB;
        if (reductions > 9) reductions = 9;  /* max 18 frames reduction, floor 12 */
        lf = (unsigned char)(LOCK_FRAMES - 2 * (unsigned char)reductions);
        if (lf < LOCK_MIN_FRAMES) lf = LOCK_MIN_FRAMES;
    }
    return lf;
}

/* game_lock: write the piece's cells, clear lines, score, check game over, spawn next. */
void game_lock(struct game *g)
{
    int rows[4];
    int nfull = 0;
    int y;
    int was_tspin;
    int difficult;

    /* lock out check: all cells at y >= 20 */
    {
        int i, all_high = 1;
        for (i = 0; i < 4; i++) {
            int cy = g->py + SHAPES[g->type][g->rot][i].dy;
            if (cy < 20) { all_high = 0; break; }
        }
        if (all_high) {
            board_place(g->type, g->rot, g->px, g->py);
            g->state = 2;
            g->events |= EV_LOCK | EV_GAMEOVER;
            return;
        }
    }

    board_place(g->type, g->rot, g->px, g->py);
    g->events |= EV_LOCK;
    g->lock_timer = 0;
    g->lock_resets = 0;

    /* B5: T-spin detection (before clearing) */
    was_tspin = tspin_detect(g);
    g->tspin = (unsigned char)was_tspin;

    /* B5: find full rows */
    for (y = 0; y < (int)BOARD_H; y++) {
        if (board_row_full(y)) {
            rows[nfull++] = y;
        }
    }

    /* B5: clear lines (sorted descending for board_clear_lines) */
    if (nfull > 0) {
        int i, j;
        /* sort descending (top to bottom) */
        for (i = 0; i < nfull - 1; i++) {
            for (j = i + 1; j < nfull; j++) {
                if (rows[i] < rows[j]) {
                    int tmp = rows[i]; rows[i] = rows[j]; rows[j] = tmp;
                }
            }
        }
        board_clear_lines(rows, nfull);
    }
    g->clear_count = (unsigned char)nfull;

    /* B5: scoring */
    if (nfull > 0 || was_tspin) {
        uint32_t base, pts;
        unsigned char job_mult;

        job_mult = g->job;
        if (job_mult > 99) job_mult = 99;

        base = clear_base(nfull, was_tspin);

        /* B2B check */
        difficult = is_difficult(nfull, was_tspin);
        if (difficult && g->b2b && nfull > 0) {
            base = b2b_value(nfull, was_tspin);
            g->events |= EV_B2B;
        }

        pts = base * (uint32_t)job_mult;
        score_add(g, pts);

        /* combo */
        g->combo++;
        if (g->combo > 0) {
            uint32_t combo_pts = 50u * (uint32_t)g->combo * (uint32_t)job_mult;
            score_add(g, combo_pts);
            g->events |= EV_COMBO;
        }

        g->b2b = (unsigned char)difficult;
        g->lines += (unsigned short)nfull;
        g->events |= EV_CLEAR;

        /* new job check: advance while lines crosses a job boundary */
        while (g->lines >= (unsigned short)(g->job * LINES_PER_JOB)) {
            g->job++;
            g->lock_frames = lock_delay_for(g);
            g->events |= EV_NEWJOB;
        }
    } else {
        /* no lines cleared: reset combo */
        g->combo = -1;
        /* T-spin with 0 lines still scores */
        if (was_tspin) {
            uint32_t base = clear_base(0, 1);
            unsigned char jm = g->job;
            if (jm > 99) jm = 99;
            score_add(g, base * (uint32_t)jm);
            g->events |= EV_TSPIN;
            g->b2b = 0;
        }
    }

    if (was_tspin && nfull > 0) {
        g->events |= EV_TSPIN;
    }

    /* spawn the next piece */
    spawn(g, g->queue[0]);
    queue_next(g);
    g->events |= EV_SPAWN;

    /* block out check */
    if (board_collides(g->type, g->rot, g->px, g->py)) {
        g->state = 2;
        g->events |= EV_GAMEOVER;
    }
}

/* game_step: run exactly one 60 Hz frame of game logic. */
void game_step(struct game *g, uint32_t held, uint32_t pressed)
{
    uint32_t eff;

    g->events = 0;

    if (g->state != 0) return;

    if (pressed & ACT_PAUSE) {
        g->state = 1;
        return;
    }

    engine_tick(&g->eng, 1);
    eff = g->eng.held;

    if (pressed & ACT_HOLD) {
        game_hold(g);
        return;
    }

    if (pressed & ACT_HARD) {
        game_hard_drop(g);
        return;
    }

    if (eff & ACT_LEFT)  game_shift(g, -1);
    if (eff & ACT_RIGHT) game_shift(g, 1);

    if (pressed & ACT_ROT_CW)   game_rotate(g, 1);
    if (pressed & ACT_ROT_CCW)  game_rotate(g, -1);
    if (pressed & ACT_ROT_180)  game_rotate(g, 0);

    if (held & ACT_DOWN) {
        game_soft_drop(g);
    } else {
        g->grav_acc += gravity_for(g->job);
        {
            while (g->grav_acc >= 65536) {
                if (!move_down(g)) {
                    g->grav_acc = 0;
                    break;
                }
                g->grav_acc -= 65536;
            }
        }
    }

    if (g->lock_timer > 0) {
        g->lock_timer--;
        if (g->lock_timer == 0) {
            game_lock(g);
        }
    } else if (!can_move_down(g)) {
        g->lock_timer = g->lock_frames;
    }
}
