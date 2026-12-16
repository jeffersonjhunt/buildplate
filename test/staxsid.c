/* staxsid.c: STAXSID, the songs on the sound card itself. Plays each JOBnn.SID of STAX.APP, pauses it at a few
 * moments, and compares both SIDs' registers (SOP_SIDREGS) with what tools/sidtrack.py wrote by that frame
 * (SIDREGS/JOBnn.REG, tools/mksid.py's). One song is followed past its end, into its loop.
 *
 * test/sidtest.c has every frame; this shows that the card loads the files, calls them as they expect, and that the
 * second SID is where they say.
 *
 * Prints a line a song and "staxsid: N songs right, M wrong".
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>

#define SONGS 10u
#define REC   50u

static unsigned char got[REC], want[REC], next[REC];
static unsigned midway;                 /* the song's pauses that came in the middle of a call */

static void wait_ms(unsigned long ms)
{
    unsigned long t = tm_ms();
    while (tm_ms() - t < ms) proc_yield();
}

static int record(unsigned fh, unsigned long n, unsigned char *to)
{
    unsigned long at;
    unsigned done;
    return fs_seek(fh, (long)(n * REC), FSS_SET, &at) == 0 && fs_read(fh, to, REC, &done) == 0 && done == REC;
}

/* The tune has been paused: are its registers those of the last call it finished? The 6510 may have been held in the
 * middle of the next, so that some are that one's already: once a song, or a tune a frame ahead would pass. A chip's
 * volume register reads 0 while paused. */
static int check(unsigned fh, unsigned song, unsigned long loop, unsigned long end)
{
    unsigned char st[SNR_TSTATUS];
    unsigned long calls, f;
    unsigned n, i, nonzero = 0, ahead = 0;

    n = sizeof st;
    if (snd_cmd(SOP_TUNE_STATUS, 0, 0, st, &n) || st[0] != 3) {
        printf("song %u: not paused: state %u\n", song, st[0]);
        return 0;
    }
    n = sizeof got;
    if (snd_cmd(SOP_SIDREGS, 0, 0, got, &n) || n != REC) return 0;
    calls = st[10] | (unsigned long)st[11] << 8;
    if (calls < 2) return 0;
    f = calls - 1;
    while (f > end) f -= end - loop;
    if (!record(fh, f + 1, want) || !record(fh, (f == end ? loop + 1 : f + 1) + 1, next)) {
        printf("song %u: no record of frame %lu\n", song, f);
        return 0;
    }
    for (i = 0; i < REC; i++) {
        if (i == 24 || i == 49) continue;
        if (got[i]) nonzero++;
        if (got[i] == want[i]) continue;
        ahead = 1;
        if (got[i] != next[i] || midway) {
            printf("song %u: call %lu: register %u is %02X, not %02X\n", song, calls, i, got[i], want[i]);
            return 0;
        }
    }
    midway += ahead;
    if (nonzero < 4) {
        printf("song %u: call %lu: silent\n", song, calls);
        return 0;
    }
    printf("%lu ", calls);
    return 1;
}

static int test(unsigned song)
{
    static char sid[] = "STAX.APP/JOB00.SID", reg[] = "SIDREGS/JOB00.REG";
    unsigned char a[10];
    unsigned long len, loop, end;
    unsigned fh, h, i, ok = 1;

    sid[12] = reg[11] = (char)('0' + song / 10);
    sid[13] = reg[12] = (char)('0' + song % 10);
    if (fs_open(sid, FSO_READ, &fh)) return 0;
    i = snd_fload(SOP_TUNE_LOAD, 0, 0, fh, 0, &h, 0, &len);
    fs_close(fh);
    if (i || fs_open(reg, FSO_READ, &fh)) return 0;
    if (!record(fh, 0, want)) return 0;
    loop = want[0] | (unsigned)want[1] << 8;
    end = want[2] | (unsigned)want[3] << 8;

    midway = 0;
    memset(a, 0, sizeof a);
    a[0] = (unsigned char)h;
    a[1] = (unsigned char)(h >> 8);
    if (snd_cmd(SOP_TUNE_PLAY, a, sizeof a, 0, 0)) ok = 0;
    for (i = 0; ok && i < (song == SONGS ? 4u : 3u); i++) {
        /* 50 ms is three calls: every pause comes as far from a call as the first, half a frame after one. */
        wait_ms(i == 3 ? (end / 3 + 1) * 50 : i ? 600 + 50 * song : 608 + 50 * song);
        if (snd_cmd(SOP_TUNE_PAUSE, 0, 0, 0, 0)) ok = 0;
        else ok = check(fh, song, loop, end);
        (void)snd_cmd(SOP_TUNE_RESUME, 0, 0, 0, 0);
    }
    (void)snd_cmd(SOP_TUNE_STOP, 0, 0, 0, 0);
    snd_free(h);
    fs_close(fh);
    printf("song %u %s\n", song, ok ? "right" : "WRONG");
    return (int)ok;
}

int main(void)
{
    unsigned song, right = 0;
    if (snd_open()) {
        printf("staxsid: error: no sound card\n");
        return 1;
    }
    for (song = 1; song <= SONGS; song++) right += (unsigned)test(song);
    snd_close();
    printf("staxsid: %u songs right, %u wrong\n", right, SONGS - right);
    return right != SONGS;
}
