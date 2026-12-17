/* jobplan.c: the keys that clear a job's ten lines in a game of the fixed seed (STAX-S), for test/job.test.
 *
 *   make jobplan        prints oo2-test steps; they go between the marks in test/job.test
 *
 * It plays the game's own engine: each piece is turned and moved at its spawn and dropped, where the stack is then
 * lowest, flattest and has the fewest holes. Run it again when the seed, the bag or the shapes change.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include "engine.h"
#include "events.h"

#define SEED 12345

static unsigned char saved[BOARD_H][BOARD_W];

static void keep(void)
{
    int x, y;
    for (y = 0; y < (int)BOARD_H; y++) for (x = 0; x < (int)BOARD_W; x++) saved[y][x] = board_cell(x, y);
}

static void put_back(void)
{
    int x, y;
    board_clear();
    for (y = 0; y < (int)BOARD_H; y++) for (x = 0; x < (int)BOARD_W; x++) if (saved[y][x]) board_set_cell(x, y, saved[y][x]);
}

/* Turn and move at the spawn. 0 if it does not go that far. */
static int place(struct game *g, int turns, int dx)
{
    int i;
    for (i = 0; i < turns; i++) if (!game_rotate(g, 1)) return 0;
    for (i = 0; i < (dx < 0 ? -dx : dx); i++) if (!game_shift(g, dx < 0 ? -1 : 1)) return 0;
    return 1;
}

static long cost(const struct game *g)
{
    long holes = 0, height = 0, bumps = 0;
    int x, y, last = -1;
    for (x = 0; x < (int)BOARD_W; x++) {
        int top = 0;
        for (y = (int)BOARD_H - 1; y >= 0; y--) {
            if (board_cell(x, y)) { if (!top) top = y + 1; }
            else if (top) holes++;
        }
        height += top;
        if (last >= 0) bumps += top > last ? top - last : last - top;
        last = top;
    }
    return height * 51 + holes * 360 + bumps * 18 - (long)g->clear_count * 76;
}

static void key(const char *k)
{
    printf("key down %s\nsleep 40\nkey up %s\nsleep 40\n", k, k);
}

int main(void)
{
    struct game g, t;
    int turns, dx, i, bt, bd, pieces = 0, moves = 0, turned = 0, spins = 0, cleared[5] = { 0 };

    game_init(&g, 1, SEED);
    while (g.job == 1 && g.state == 0 && pieces < 60) {
        long best = 0;
        int found = 0;
        bt = bd = 0;
        keep();
        for (turns = 0; turns < 4; turns++) {
            for (dx = -6; dx <= 6; dx++) {
                long c;
                t = g;
                if (place(&t, turns, dx)) {
                    game_hard_drop(&t);
                    c = cost(&t);
                    if (!found || c < best) { found = 1; best = c; bt = turns; bd = dx; }
                }
                put_back();
            }
        }
        place(&g, bt, bd);
        game_hard_drop(&g);
        pieces++;
        moves += bd < 0 ? -bd : bd;
        turned += bt;
        if (g.tspin) spins++;
        else cleared[g.clear_count]++;
        for (i = 0; i < bt; i++) key("x");
        for (i = 0; i < (bd < 0 ? -bd : bd); i++) key(bd < 0 ? "left" : "right");
        key("space");
    }
    fprintf(stderr, "jobplan: %d pieces, %u lines, job %u, score %lu\n", pieces, g.lines, g.job, (unsigned long)g.score);
    fprintf(stderr, "effects: move %d, rotate %d, hard drop %d, single %d, double %d, triple %d, quad %d, T-spin %d\n",
            moves, turned, cleared[0], cleared[1], cleared[2], cleared[3], cleared[4], spins);
    for (i = 3; i >= 0; i--) {
        int x;
        for (x = 0; x < (int)BOARD_W; x++) fputc(" IOTSZJL"[board_cell(x, i)] == ' ' ? '.' : " IOTSZJL"[board_cell(x, i)], stderr);
        fputc('\n', stderr);
    }
    return g.job == 2 && g.state == 0 ? 0 : 1;
}
