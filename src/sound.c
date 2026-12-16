/* sound.c: the sound card: the ten jobs' songs.
 *
 * The .sid files go from the disk straight into the card's store, all ten at the start, and the card's own 6510 plays
 * one at no cost to the game. A song goes round by itself, so it should never end: if the card says one stalled,
 * jammed or ended, it is started again once, and if that fails too the job goes on in silence.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>
#include "files.h"
#include "sound.h"

#define SONGS 10u

unsigned sound_tunes;

static int have_card;
static unsigned tune[SONGS];            /* the card's handles, 0 for a song that isn't there */
static unsigned playing;                /* the handle of the one playing or paused, 0 none */
static int again;                       /* it has been started again already */

static void command(unsigned op)
{
    if (playing) (void)snd_cmd(op, 0, 0, 0, 0);
}

int sound_open(void)
{
    static char name[] = "JOB00.SID";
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
    return 1;
}

void sound_close(void)
{
    if (have_card) (void)snd_close();
    have_card = 0;
    playing = 0;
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
    if (have_card && tune[i]) start(tune[i]);
}

void sound_pause(void)  { command(SOP_TUNE_PAUSE); }
void sound_resume(void) { command(SOP_TUNE_RESUME); }

void sound_stop(void)
{
    command(SOP_TUNE_STOP);
    playing = 0;
}

void sound_volume(unsigned vol)
{
    unsigned char a[2];
    if (!have_card) return;
    a[0] = 0;                           /* the mix's source 0: the tunes */
    a[1] = (unsigned char)(vol * 51 / 2);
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
