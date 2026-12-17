/* sound.c: the sound card: the ten jobs' songs and the sixteen effects.
 *
 * The .sid files go from the disk straight into the card's store, all ten at the start, and the card's own 6510 plays
 * one at no cost to the game. A song goes round by itself, so it should never end: if the card says one stalled,
 * jammed or ended, it is started again once, and if that fails too the job goes on in silence.
 *
 * The effects are the card's sound bank, STAX.SFX (tools/mkbank.py says what is in it), loaded once. The card hands
 * out the voices; a song has both SIDs, so an effect is always the ES5503's. One of its voices is quiet beside a song,
 * so an effect takes two, one in each ear, the whole mix is turned up by 6 dB, and the songs are kept well below what
 * the card could give them, each at its own level (songlevel.h), so that all are as loud beside the effects.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>
#include "files.h"
#include "sound.h"
#include "songlevel.h"

#define SONGS 10u

unsigned sound_tunes, sound_refused;
unsigned sound_effects[SFX_N];

/* The effects' priorities, in sfx.h's order: the card never takes a voice from a higher one for a lower. */
static const unsigned char priority[SFX_N] = {
    0, 0, 0,                            /* move, rotate, hold */
    1, 1, 1, 1, 1,                      /* hard drop, lock, single, double, triple */
    2, 2, 2,                            /* quad, T-spin, new job */
    3,                                  /* line stop */
    1, 1,                               /* count, go */
    0, 0,                               /* menu move, menu select */
};
#define NONE SFX_N

static int have_bank;
static unsigned asked = NONE;           /* the frame's effect so far */

static int have_card;
static unsigned tune[SONGS];            /* the card's handles, 0 for a song that isn't there */
static unsigned playing;                /* the handle of the one playing, 0 none */
static int again;                       /* it has been started again already */
static unsigned volume = 10;            /* the songs', 0-10 */
static unsigned song;                   /* the job's, 0-9 */

/* The bank: each sample into the card's store, then the table, with the handles of the samples its
 * definitions name by number. */
static int load_bank(void)
{
    static unsigned long index[SFX_INDEX / 4];
    static unsigned char table[SFX_N * SFX_DEF];
    static unsigned sample[SFX_N];      /* their handles */
    unsigned char *p;
    unsigned char a[18];
    unsigned fh, i, done, none, ok;
    unsigned long n;

    if (files_open("STAX.SFX", &fh)) return 0;
    ok = fs_read(fh, index, SFX_INDEX, &done) == 0 && done == SFX_INDEX && index[2 * SFX_N + 1] == sizeof table
         && fs_seek(fh, (long)index[2 * SFX_N], FSS_SET, &n) == 0
         && fs_read(fh, table, sizeof table, &done) == 0 && done == sizeof table;
    memset(a, 0, sizeof a);
    a[8] = (unsigned char)(20000u & 255u);              /* the rate they were made at; unsigned, no loop */
    a[9] = (unsigned char)(20000u >> 8);
    for (i = 0; ok && i < SFX_N; i++) {
        ok = fs_seek(fh, (long)index[2 * i], FSS_SET, &n) == 0
             && snd_fload(SOP_SAMPLE_LOAD, a, sizeof a, fh, index[2 * i + 1], &sample[i], 0, &n) == 0;
    }
    fs_close(fh);
    for (i = 0; ok && i < SFX_N; i++) {
        p = table + i * SFX_DEF + SFX_DEF_SAMPLE;
        ok = p[0] < SFX_N && p[1] == 0;
        if (ok) {
            n = sample[p[0]];
            p[0] = (unsigned char)n;
            p[1] = (unsigned char)(n >> 8);
        }
    }
    memset(a, 0, 5);                                    /* from effect 0 */
    return ok && snd_load(SOP_EFFECT_LOAD, a, 5, table, sizeof table, &none, 0) == 0;
}

int sound_open(void)
{
    static char name[] = "JOB00.SID";
    unsigned char gain[2];
    unsigned i, fh;
    unsigned long n;

    if (snd_open()) return 0;
    have_card = 1;
    for (i = 0; i < SONGS; i++) {
        name[3] = (char)('0' + (i + 1) / 10);
        name[4] = (char)('0' + (i + 1) % 10);
        if (files_open(name, &fh)) continue;
        if (snd_fload(SOP_TUNE_LOAD, 0, 0, fh, 0, &tune[i], 0, &n)) tune[i] = 0;
        fs_close(fh);
    }
    sound_volume(10);
    gain[0] = 0;                        /* the EQ's preamp; its bands stay flat */
    gain[1] = 12;                       /* in half dB */
    if (snd_cmd(SOP_EQ, gain, 2, 0, 0) == 0) {
        gain[0] = 1;                    /* on, until the card is given back */
        (void)snd_cmd(SOP_EQ_ON, gain, 1, 0, 0);
    }
    have_bank = load_bank();
    return 1;
}

void sound_close(void)
{
    if (have_card) (void)snd_close();
    have_card = have_bank = 0;
    playing = 0;
}

void sound_effect(unsigned sfx)
{
    if (asked == NONE || priority[sfx] > priority[asked]) asked = sfx;
}

void sound_frame(void)
{
    unsigned char a[7];
    unsigned sfx = asked, ear, heard = 0;

    asked = NONE;
    if (sfx == NONE || !have_bank) return;
    a[0] = (unsigned char)sfx;
    a[1] = 255;                         /* the volume */
    a[3] = priority[sfx];
    a[4] = a[5] = 0;                    /* its own pitch */
    a[6] = 2;                           /* on the ES5503 */
    for (ear = 0; ear < 2; ear++) {
        a[2] = ear ? 255 : 0;           /* hard right, hard left: in the middle a voice gives each ear half */
        if (snd_cmd(SOP_PLAY, a, sizeof a, 0, 0) == 0) heard = 1;
    }
    if (heard) sound_effects[sfx]++;
    else sound_refused++;
}

/* Play a tune: its start song, its own clock, until stopped, no fade. */
static void start(unsigned handle)
{
    unsigned char a[10];
    memset(a, 0, sizeof a);
    a[0] = (unsigned char)handle;
    a[1] = (unsigned char)(handle >> 8);
    playing = 0;
    if (snd_cmd(SOP_TUNE_PLAY, a, sizeof a, 0, 0) == 0) {
        playing = handle;
        sound_tunes++;
    }
}

void sound_job(unsigned job)
{
    unsigned i = (job > SONGS ? SONGS : job) - 1;
    sound_stop();
    again = 0;
    song = i;
    sound_volume(volume);               /* this song's level, before it starts */
    if (have_card && tune[i]) start(tune[i]);
}

void sound_stop(void)
{
    if (playing) (void)snd_cmd(SOP_TUNE_STOP, 0, 0, 0, 0);
    playing = 0;
}

void sound_volume(unsigned vol)
{
    unsigned char a[2];
    volume = vol;
    if (!have_card) return;
    a[0] = 0;                           /* the mix's source 0: the tunes */
    a[1] = (unsigned char)(vol * song_level[song] / 10);
    (void)snd_cmd(SOP_MIX, a, sizeof a, 0, 0);
}

void sound_event(const struct in_event *ev)
{
    const struct in_sound *s = (const struct in_sound *)ev;
    unsigned handle;

    if (s->event != SEV_TUNE_STALL && s->event != SEV_TUNE_JAM && s->event != SEV_TUNE_ENDED) return;
    handle = s->data[0] | (unsigned)s->data[1] << 8;
    if (!playing || handle != playing) return;          /* an old one's, from before it was stopped */
    sound_stop();
    if (again) return;
    again = 1;
    start(handle);
}
