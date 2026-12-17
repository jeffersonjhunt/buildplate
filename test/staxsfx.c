/* staxsfx.c: STAXSFX, the effects on the sound card itself, by the game's own src/sound.c. Asks for each of the
 * sixteen, and for each checks that the card was heard (SOP_LEVELS), in both ears, and
 * that its voices were done (SEV_VOICE_DONE, the card's event) when that sample is over: each effect plays its own
 * sample, at its own rate, to its end. How long that is comes from the .wav files in audio/sfx/, not from the bank
 * (build/sfxwavs.h, which the Makefile writes).
 *
 * Then the rules of a frame: of two effects asked for, the one of the higher priority plays, and of two alike the
 * first. Then, with every voice busy, what the card says of the effect that takes one (SEV_VOICE_STOLEN): the
 * priority it was played at, which must be the spec's.
 *
 * Then the player's volumes: the music's or the effects' at 0 silences its own and not the other's, and off plays
 * nothing. The master's can't be seen here: the card's meter comes before it.
 *
 * Prints a line an effect and "staxsfx: N effects right, M wrong".
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <string.h>
#include <os.h>
#include "files.h"
#include "sound.h"

/* The .wav files, and the samples in each. */
static const struct { const char *name; unsigned n; } wav[] = {
#include "sfxwavs.h"
};

/* The effects, in the spec's order. */
static const char *const order[SFX_N] = {
    "move", "rotate", "hold", "hard-drop", "lock", "single", "double", "triple", "quad", "t-spin", "new-job",
    "line-stop", "count", "go", "menu-move", "menu-select"
};
/* And their priorities. */
static const unsigned char at[SFX_N] = { 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 3, 1, 1, 0, 0 };

#define SLACK 5                         /* ms over the sample: the release, and how often this looks. Never under. */

/* The loudest each ear has been, from the level meter (SOP_LEVELS' last two). */
static unsigned ear[2];

static void meter(void)
{
    unsigned char lv[SNR_LEVELS];
    unsigned n = sizeof lv;

    if (snd_cmd(SOP_LEVELS, 0, 0, lv, &n) || n != sizeof lv) return;
    if (lv[SNR_LEVELS - 2] > ear[0]) ear[0] = lv[SNR_LEVELS - 2];
    if (lv[SNR_LEVELS - 1] > ear[1]) ear[1] = lv[SNR_LEVELS - 1];
}

/* Play what was asked for and wait for its two voices to be done. The effect, or -1; the ms to the last one's end, and
 * the loudest it was in the ear that had less of it. */
static int hear(unsigned long *ms, unsigned *loud)
{
    static struct in_event ev[8];
    unsigned long from = tm_ms();
    unsigned n, i, done = 0;

    ear[0] = ear[1] = 0;
    sound_frame();
    while (tm_ms() - from < 3000) {
        meter();
        if (in_read(ev, 8, 0, &n)) return -1;
        for (i = 0; i < n; i++) {
            const struct in_sound *s = (const struct in_sound *)&ev[i];
            if (s->kind == IEK_SOUND && s->event == SEV_VOICE_DONE) {
                *ms = s->time - from;
                *loud = ear[0] < ear[1] ? ear[0] : ear[1];
                if (++done == 2) return s->data[1];
            }
        }
    }
    return -1;
}

/* Ask for an effect, and the priority at which it takes another's voice, or -1 if it takes none. */
static int takes(unsigned sfx)
{
    static struct in_event ev[8];
    unsigned long from = tm_ms();
    unsigned n, i;
    int at = -1;

    sound_effect(sfx);
    sound_frame();
    do {
        if (in_read(ev, 8, 0, &n)) return -1;
        for (i = 0; i < n; i++) {
            const struct in_sound *s = (const struct in_sound *)&ev[i];
            if (s->kind == IEK_SOUND && s->event == SEV_VOICE_STOLEN) at = s->data[2];
        }
    } while (tm_ms() - from < 4);       /* it may take two */
    return at;
}

/* Whether job 1's song is heard, and then, alone, an effect. The song's first half second is let go by, and the meter
 * falls back to nothing after each. */
static unsigned song_heard(void)
{
    static struct in_event ev[8];
    unsigned long from;
    unsigned n;

    sound_job(1);
    tm_sleep(500);
    meter();
    ear[0] = ear[1] = 0;
    for (from = tm_ms(); tm_ms() - from < 1000;) {
        meter();
        (void)in_read(ev, 8, 0, &n);
    }
    n = ear[0] || ear[1];               /* now: the card ticks as it takes the chips back from a song */
    sound_stop();
    tm_sleep(1500);
    meter();
    return n;
}

static unsigned effect_heard(void)
{
    unsigned long ms;
    unsigned loud = 0;
    sound_effect(SFX_QUAD);
    (void)hear(&ms, &loud);
    tm_sleep(1500);
    meter();
    return loud > 0;
}

/* 1 if each volume at 0 silences its own and not the other's, and off plays nothing. */
static int volumes(void)
{
    static struct settings v;
    unsigned tunes, played;
    int ok;

    v.music = v.effects = 1;
    v.master_vol = 10;
    v.music_vol = 0;
    v.effect_vol = 7;
    sound_set(&v);
    ok = !song_heard() && effect_heard();
    v.music_vol = 7;
    v.effect_vol = 0;
    sound_set(&v);
    ok = ok && song_heard() && !effect_heard();

    /* Off: nothing starts. On again: the song that should be playing. */
    v.music = v.effects = 0;
    sound_set(&v);
    tunes = sound_tunes;
    played = sound_effects[SFX_QUAD];
    sound_job(9);
    sound_effect(SFX_QUAD);
    sound_frame();
    ok = ok && sound_tunes == tunes && sound_effects[SFX_QUAD] == played;
    v.music = 1;
    sound_set(&v);
    ok = ok && sound_tunes == tunes + 1;
    return ok;
}

int main(void)
{
    static struct in_event ev[8];
    unsigned long ms = 0, want;
    unsigned i, j, loud = 0, right = 0, rules = 0;
    int got;

    if (!files_find() || !sound_open() || in_open(INK_SOUND, 0)) {
        printf("staxsfx: error: no bundle or no sound card\n");
        return 1;
    }
    for (i = 1; i <= 10; i++) sound_job(i);
    sound_stop();
    if (sound_tunes != 10) printf("WRONG: only %u songs start\n", sound_tunes);
    for (i = 0; i < SFX_N; i++) {
        want = 0;
        loud = 0;
        for (j = 0; j < sizeof wav / sizeof wav[0]; j++)
            if (strcmp(wav[j].name, order[i]) == 0) want = wav[j].n / 20;   /* 20,000 a second */
        sound_effect(i);
        got = hear(&ms, &loud);
        if (got == (int)i && want > 0 && ms >= want && ms < want + SLACK && loud > 0)
            right++;
        else printf("WRONG: ");
        printf("effect %u %s: %d done in %lu ms of %lu, level %u\n", i, order[i], got, ms, want, loud);
    }
    sound_effect(SFX_LOCK);
    sound_effect(SFX_QUAD);
    sound_effect(SFX_MOVE);
    rules += hear(&ms, &loud) == SFX_QUAD;
    sound_effect(SFX_HARD_DROP);
    sound_effect(SFX_LOCK);
    rules += hear(&ms, &loud) == SFX_HARD_DROP;
    for (i = 0; i < SFX_N; i++) {
        /* "Hold", at 0, until one takes another's voice: there are no more, so the next takes one too. */
        for (j = 0; j < 64 && takes(SFX_HOLD) < 0; j++) { }
        got = takes(i);
        if (got == at[i]) rules++;
        else printf("WRONG: effect %u %s: took a voice at %d, not %u\n", i, order[i], got, at[i]);
        tm_sleep(1500);                 /* until all of them are done */
        while (in_read(ev, 8, 0, &j) == 0 && j) { }
    }
    if (rules != 2 + SFX_N || sound_refused)
        printf("WRONG: the one that plays of several, or its priority, or %u refused\n", sound_refused);
    if (!volumes()) {
        printf("WRONG: the volumes\n");
        rules = 0;
    }
    sound_close();
    in_close();
    printf("staxsfx: %u effects right, %u wrong\n", right, SFX_N - right);
    return right != SFX_N || rules != 2 + SFX_N;
}
