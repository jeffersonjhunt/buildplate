/* engine/game.c: B4 — the game's piece-of-life: movement, gravity, lock delay, hold.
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
    EV_CLEAR    = 1u << 5,   /* B5 */
    EV_SPAWN    = 1u << 6,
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
    g->score += pts;
    if (g->score > SCORE_MAX) g->score = SCORE_MAX;
}

/* queue_next: shift the queue left and append the next piece from the bag.
 * bag_next handles bag refilling internally. */
static void queue_next(struct game *g)
{
    int i;
    for (i = 0; i < 4; i++) {
        g->queue[i] = g->queue[i + 1];
    }
    g->queue[4] = bag_next(&g->rng, g->bag, &g->bag_left);
}

/* spawn: place the active piece at the spawn position.
 * The box origin (px, py) is the bottom-left corner. board_x = px + dx, board_y = py + dy.
 * dy goes up from the box origin (matching the board's y-upward convention).
 * The piece's lowest cell has the smallest dy; its board_y = py + min_dy.
 * We want that at row 20 (just above the visible field), so py = 20 - min_dy.
 * Then immediately attempt to drop one row.
 * Box x = 3: I and O span columns 3-6, others span columns 3-5. */
static void spawn(struct game *g, unsigned char type)
{
    int min_dy = 99;
    int i;

    g->type = type;
    g->rot = ROT_0;
    g->px = 3;  /* box left at column 3 */
    g->grav_acc = 0;
    g->lock_timer = 0;
    g->lock_resets = 0;
    g->hold_used = 0;

    /* find the lowest cell (smallest dy) */
    for (i = 0; i < 4; i++) {
        if (SHAPES[type][ROT_0][i].dy < min_dy)
            min_dy = SHAPES[type][ROT_0][i].dy;
    }
    g->py = 20 - min_dy;
    g->lowest_y = g->py;

    /* immediately attempt to drop one row */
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
    g->rng = rng_seed ? rng_seed : 1;  /* xorshift16 state must never be 0 */
    g->score = 0;
    g->lines = 0;
    g->state = 0;  /* playing */
    g->events = 0;
    g->bag_left = 0;

    board_clear();
    g->bag_left = 0;  /* bag_next will init the bag on first call */

    /* fill the queue with 5 pieces */
    {
        int i;
        for (i = 0; i < 5; i++) {
            g->queue[i] = bag_next(&g->rng, g->bag, &g->bag_left);
        }
    }

    /* spawn the first piece */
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
    /* update lowest_y: if we moved to a new lowest row, reset the lock counters */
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
    g->events |= EV_SHIFT;
    /* if on the ground, this is a move reset */
    if (g->lock_timer > 0 && g->lock_resets < LOCK_MAX_RESETS) {
        g->lock_timer = LOCK_FRAMES;
        g->lock_resets++;
    }
    return 1;
}

/* game_rotate: rotate CW, CCW, or 180°. Returns 1 if the rotation succeeded. */
int game_rotate(struct game *g, int dir)
{
    int from, to, k;

    if (dir == 0) {
        /* 180° rotation: no kicks, just a fit test */
        to = (g->rot + 2) & 3;
        if (srs_kick_180(g->type, g->rot, g->px, g->py) < 0)
            return 0;
        g->rot = to;
    } else {
        /* CW or CCW with SRS kicks */
        from = g->rot;
        to = dir > 0 ? (from + 1) & 3 : (from + 3) & 3;
        k = srs_kick(g->type, from, to, g->px, g->py);
        if (k < 0)
            return 0;
        g->rot = to;
        /* apply the kick offset */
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

    /* a kick may have moved the piece to a new lowest row: reset the lock counters */
    if (g->py < g->lowest_y) {
        g->lowest_y = g->py;
        g->lock_resets = 0;
        g->lock_timer = 0;
    }

    g->events |= EV_ROTATE;
    /* if on the ground, this is a move reset */
    if (g->lock_timer > 0 && g->lock_resets < LOCK_MAX_RESETS) {
        g->lock_timer = LOCK_FRAMES;
        g->lock_resets++;
    }
    return 1;
}

/* game_soft_drop: move down one row at 20x gravity (capped at 1 row/frame
 * unless gravity is already faster). Awards 1 point per row. */
int game_soft_drop(struct game *g)
{
    uint32_t speed = gravity_for(g->job) * 20;
    if (speed < 65536) speed = 65536;  /* at least 1 row per frame */
    g->grav_acc += speed;
    {
        int rows = 0;
        while (g->grav_acc >= 65536) {
            if (!move_down(g)) break;
            rows++;
            g->grav_acc -= 65536;
        }
        if (rows > 0) {
            score_add(g, rows);  /* 1 point per row */
            return 1;
        }
    }
    return 0;
}

/* game_hard_drop: move to the lowest valid position and lock immediately.
 * Awards 2 points per row. Bypasses the lock delay. */
void game_hard_drop(struct game *g)
{
    int rows = 0;
    while (can_move_down(g)) {
        g->py--;
        rows++;
    }
    if (rows > 0) {
        score_add(g, (uint32_t)rows * 2);  /* 2 points per row */
    }
    g->events |= EV_HARD;
    game_lock(g);
}

/* game_hold: swap the active piece with the held piece (or the next queue piece).
 * Hold can be used once per piece. */
int game_hold(struct game *g)
{
    unsigned char tmp;
    if (g->hold_used) return 0;

    if (g->hold_type == 0) {
        /* no held piece: take from the queue */
        g->hold_type = g->type;
        spawn(g, g->queue[0]);
        queue_next(g);
    } else {
        /* swap with the held piece */
        tmp = g->hold_type;
        g->hold_type = g->type;
        spawn(g, tmp);
    }
    g->hold_used = 1;
    g->events |= EV_HOLD;
    /* check for block-out: if the new piece collides at spawn, game over */
    if (board_collides(g->type, g->rot, g->px, g->py)) {
        g->state = 2;
    }
    return 1;
}

/* game_lock: write the piece's cells into the board, clear lines (B5),
 * score (B5), spawn the next piece. */
void game_lock(struct game *g)
{
    board_place(g->type, g->rot, g->px, g->py);
    g->events |= EV_LOCK;
    g->lock_timer = 0;
    g->lock_resets = 0;

    /* B5: line clears and scoring go here */

    /* spawn the next piece */
    spawn(g, g->queue[0]);
    queue_next(g);
    g->events |= EV_SPAWN;

    /* check for block out: if the new piece collides at spawn, game over */
    if (board_collides(g->type, g->rot, g->px, g->py)) {
        g->state = 2;  /* over */
    }
}

/* game_step: run exactly one 60 Hz frame of game logic.
 * held: the actions currently held (from the input system).
 * pressed: the actions pressed this frame. */
void game_step(struct game *g, uint32_t held, uint32_t pressed)
{
    uint32_t eff;

    g->events = 0;

    if (g->state != 0) return;  /* paused or over */

    /* handle pause */
    if (pressed & ACT_PAUSE) {
        g->state = 1;
        return;
    }

    /* tick the engine (DAS/ARR, frame counter) */
    engine_tick(&g->eng, 1);

    /* the effective held mask: what the engine says is held after DAS/ARR */
    eff = g->eng.held;

    /* handle hold */
    if (pressed & ACT_HOLD) {
        game_hold(g);
        return;  /* a new piece spawned, skip the rest of this frame */
    }

    /* handle hard drop */
    if (pressed & ACT_HARD) {
        game_hard_drop(g);
        return;
    }

    /* handle shift (DAS/ARR from the engine) */
    if (eff & ACT_LEFT)  game_shift(g, -1);
    if (eff & ACT_RIGHT) game_shift(g, 1);

    /* handle rotation */
    if (pressed & ACT_ROT_CW)   game_rotate(g, 1);
    if (pressed & ACT_ROT_CCW)  game_rotate(g, -1);
    if (pressed & ACT_ROT_180)  game_rotate(g, 0);

    /* handle soft drop */
    if (held & ACT_DOWN) {
        game_soft_drop(g);
    } else {
        /* normal gravity. grav_acc is uint32_t; at job 10 (154742/frame) it
         * overflows after ~28M frames, far beyond the lock delay's 30-frame
         * cap, so the overflow is unreachable. */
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

    /* lock delay */
    if (g->lock_timer > 0) {
        g->lock_timer--;
        if (g->lock_timer == 0) {
            game_lock(g);
        }
    } else if (!can_move_down(g)) {
        /* just hit the ground: start the lock delay */
        g->lock_timer = LOCK_FRAMES;
    }
}
