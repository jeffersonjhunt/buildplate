/* settings.c: the settings and the high score, and their files.
 *
 * A file is two letters that say which it is, a version, the length of what follows, that many bytes, and a checksum of
 * all of it. One that isn't exactly that, or that holds a value the game can't, counts as missing. A write cut
 * short leaves one of those.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>
#include "stax.h"
#include "files.h"
#include "settings.h"

#define VERSION 1
#define HEAD    4u
#define BODY    32u                 /* at most */

static const struct settings defaults = {
    1, 1, 1, 1,
    10, 7, 7,
    DAS_FRAMES, ARR_FRAMES,
    { { 0x50, 0 }, { 0x4F, 0 }, { 0x51, 0 }, { 0x2C, 0 },       /* the arrows; space */
      { 0x52, 0x1B }, { 0x1D, 0 }, { 0x04, 0 },                 /* up and X; Z; A */
      { 0x06, 0xE1 }, { 0x13, 0 } }                             /* C and the left shift; P */
};

struct settings set;
uint32_t hiscore;

static unsigned char buf[HEAD + BODY + 2 + 1];        /* one more, to see a file that is too long */

/* The checksum of the first n bytes: two sums, so that bytes out of order don't pass. */
static void checksum(unsigned n, unsigned char *out)
{
    unsigned char a = 0x55, b = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        a += buf[i];
        b += a;
    }
    out[0] = a;
    out[1] = b;
}

static int load(const char *name, char what, void *body, unsigned n)
{
    unsigned char sum[2];
    unsigned fh, e, done;

    if (files_open(name, &fh)) return 0;
    e = fs_read(fh, buf, HEAD + n + 3, &done);
    fs_close(fh);
    if (e || done != HEAD + n + 2) return 0;
    checksum(HEAD + n, sum);
    if (buf[0] != 'S' || buf[1] != what || buf[2] != VERSION || buf[3] != n) return 0;
    if (buf[HEAD + n] != sum[0] || buf[HEAD + n + 1] != sum[1]) return 0;
    memcpy(body, buf + HEAD, n);
    return 1;
}

static void save(const char *name, char what, const void *body, unsigned n)
{
    static int told;
    unsigned fh, e, done = 0;

    buf[0] = 'S';
    buf[1] = what;
    buf[2] = VERSION;
    buf[3] = (unsigned char)n;
    memcpy(buf + HEAD, body, n);
    checksum(HEAD + n, buf + HEAD + n);
    e = files_create(name, &fh);
    if (!e) {
        e = fs_write(fh, buf, HEAD + n + 2, &done);
        if (fs_close(fh) && !e) e = 1;
    }
    if ((e || done != HEAD + n + 2) && !told) {
        told = 1;
        con_eputs("stax: can't save ");
        con_eputs(name);
        con_eputs("\n");
    }
}

void settings_keys_default(void)
{
    memcpy(set.key, defaults.key, sizeof set.key);
}

void settings_load(void)
{
    if (!load("SETTINGS.DAT", 'S', &set, sizeof set) ||
        set.ghost > 1 || set.music > 1 || set.effects > 1 || set.backdrops > 1 ||
        set.master_vol > VOL_MAX || set.music_vol > VOL_MAX || set.effect_vol > VOL_MAX ||
        set.das < DAS_MIN || set.das > DAS_MAX || set.arr > ARR_MAX)
        set = defaults;
    if (!load("HISCORE.DAT", 'H', &hiscore, sizeof hiscore) || hiscore > SCORE_MAX) hiscore = 0;
}

void settings_save(void)
{
    save("SETTINGS.DAT", 'S', &set, sizeof set);
}

void hiscore_save(uint32_t score)
{
    hiscore = score;
    save("HISCORE.DAT", 'H', &hiscore, sizeof hiscore);
}
