/* staxset.c: STAXSET, the settings' and the high score's files on the card, by the game's own src/settings.c, in the
 * bundle beside it. What is saved is what loads; and a file that is missing, cut short, too long, damaged in any one
 * byte, or holding a value the game can't, is as if there were none.
 *
 * Prints "staxset: N passed, M failed".
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>
#include "files.h"
#include "settings.h"

static unsigned passed, failed;
static struct settings plain, mine;
static unsigned char good[64];

static void check(int ok, const char *what, unsigned n)
{
    if (ok) {
        passed++;
    } else {
        failed++;
        printf("staxset: WRONG: %s %u\n", what, n);
    }
}

static const char *path(const char *name)
{
    static char p[64];
    strcpy(p, "STAX.APP/");
    strcat(p, name);
    return p;
}

/* A file of the bundle's, whole: its length. */
static unsigned get(const char *name)
{
    unsigned fh, n = 0;
    if (files_open(name, &fh)) return 0;
    if (fs_read(fh, good, sizeof good, &n)) n = 0;
    fs_close(fh);
    return n;
}

static void put(const char *name, unsigned n)
{
    unsigned fh, done = 0;
    if (files_create(name, &fh) == 0) {
        (void)fs_write(fh, good, n, &done);
        fs_close(fh);
    }
    if (done != n) check(0, "can't write a test file of", n);
}

/* Both files' loads, with rubbish in memory first. */
static void load(void)
{
    memset(&set, 0xAA, sizeof set);
    hiscore = 0xAAAAAAAAuL;
    settings_load();
}

static void is_default(const char *what, unsigned n)
{
    load();
    check(memcmp(&set, &plain, sizeof set) == 0, what, n);
}

static void no_score(const char *what, unsigned n)
{
    load();
    check(hiscore == 0, what, n);
}

int main(void)
{
    unsigned n, i;

    (void)files_find();
    (void)fs_delete(path("SETTINGS.DAT"));
    (void)fs_delete(path("HISCORE.DAT"));

    /* Missing: the spec's defaults. */
    load();
    plain = set;
    check(hiscore == 0, "no high score", 0);
    check(set.ghost == 1 && set.music == 1 && set.effects == 1 && set.backdrops == 1, "all on", 0);
    check(set.das == 10 && set.arr == 2, "das and arr", set.das);
    check(set.key[KA_LEFT][0] == 0x50 && set.key[KA_HARD][0] == 0x2C && set.key[KA_ROT_CW][1] == 0x1B, "the keys", 0);

    /* Saved and loaded: every byte another than the default's. */
    set.ghost = set.music = set.effects = set.backdrops = 0;
    set.master_vol = 3;
    set.music_vol = 0;
    set.effect_vol = 10;
    set.das = 18;
    set.arr = 0;
    for (i = 0; i < KA_N; i++) {
        set.key[i][0] = (unsigned char)(0x1E + i);
        set.key[i][1] = (unsigned char)(0xE8 + i);
    }
    mine = set;
    settings_save();
    hiscore_save(99999999uL);
    load();
    check(memcmp(&set, &mine, sizeof set) == 0, "the settings come back", 0);
    check(hiscore == 99999999uL, "the high score comes back", 0);

    /* Every byte damaged, one at a time; each length too short; one too long; and the good one once more. */
    n = get("SETTINGS.DAT");
    check(n > sizeof set, "the settings' file", n);
    for (i = 0; i < n; i++) {
        good[i] ^= 0x10;
        put("SETTINGS.DAT", n);
        good[i] ^= 0x10;
        is_default("settings damaged at", i);
    }
    for (i = 0; i < n; i += 5) {
        put("SETTINGS.DAT", i);
        is_default("settings cut to", i);
    }
    put("SETTINGS.DAT", n + 1);
    is_default("settings too long", n + 1);
    put("SETTINGS.DAT", n);
    load();
    check(memcmp(&set, &mine, sizeof set) == 0, "the settings' good file", n);

    n = get("HISCORE.DAT");
    check(n > sizeof hiscore, "the high score's file", n);
    for (i = 0; i < n; i++) {
        good[i] ^= 0x10;
        put("HISCORE.DAT", n);
        good[i] ^= 0x10;
        no_score("high score damaged at", i);
    }
    put("HISCORE.DAT", n - 1);
    no_score("high score cut to", n - 1);

    /* Well made, but no value the game has. */
    hiscore_save(100000000uL);
    no_score("high score past the top", 0);
    for (i = 0; i < 9; i++) {
        static const unsigned char bad[9] = { 2, 2, 2, 2, 11, 11, 11, 19, 7 };
        set = mine;
        ((unsigned char *)&set)[i] = bad[i];
        settings_save();
        is_default("a setting out of range", i);
    }
    set = mine;
    set.das = 2;
    settings_save();
    is_default("das too short", 2);

    printf("staxset: %u passed, %u failed\n", passed, failed);
    return 0;
}
