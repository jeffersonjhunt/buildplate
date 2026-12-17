/* staxsfx.c: STAXSFX, the effects on the sound card itself, by the game's own src/sound.c. Asks for each of the sixteen,
 * and for each checks that the card was heard (SOP_LEVELS) and that its voice was done (SEV_VOICE_DONE, the card's
 * event) when that sample is over: each effect plays its own sample, at its own rate, to its end.
 *
 * Then the rules of a frame: of two effects asked for, the one of the higher priority plays, and of two alike the first.
 *
 * Prints a line an effect and "staxsfx: N effects right, M wrong".
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <os.h>
#include "files.h"
#include "sound.h"

#define SLACK 40                        /* ms: the release, and how often this looks */

/* Play what was asked for and wait for its voice to be done. The effect, or -1; its ms, and the loudest it was. */
static int hear(unsigned long *ms, unsigned *loud)
{
    static struct in_event ev[8];
    unsigned char lv[SNR_LEVELS];
    unsigned long from = tm_ms();
    unsigned n, i;

    *loud = 0;
    sound_frame();
    while (tm_ms() - from < 3000) {
        n = sizeof lv;
        if (snd_cmd(SOP_LEVELS, 0, 0, lv, &n) == 0)
            for (i = 0; i < n; i++) if (lv[i] > *loud) *loud = lv[i];
        if (in_read(ev, 8, 0, &n)) return -1;
        for (i = 0; i < n; i++) {
            const struct in_sound *s = (const struct in_sound *)&ev[i];
            if (s->kind == IEK_SOUND && s->event == SEV_VOICE_DONE) {
                *ms = s->time - from;
                return s->data[1];
            }
        }
    }
    return -1;
}

int main(void)
{
    static unsigned long index[SFX_INDEX / 4];
    unsigned long ms = 0, want;
    unsigned fh, n, i, loud, right = 0, rules = 0;
    int got;

    if (!files_find() || files_open("STAX.SFX", &fh) || fs_read(fh, index, SFX_INDEX, &n) || n != SFX_INDEX) {
        printf("staxsfx: error: no bank\n");
        return 1;
    }
    fs_close(fh);
    if (!sound_open() || in_open(INK_SOUND, 0)) {
        printf("staxsfx: error: no sound card\n");
        return 1;
    }
    for (i = 0; i < SFX_N; i++) {
        want = index[2 * i + 1] / 20;   /* 20,000 a second */
        sound_effect(i);
        got = hear(&ms, &loud);
        if (got == (int)i && ms + SLACK > want && ms < want + SLACK && loud > 0) right++;
        else printf("WRONG: ");
        printf("effect %u: %d done in %lu ms of %lu, level %u\n", i, got, ms, want, loud);
    }
    sound_effect(SFX_LOCK);
    sound_effect(SFX_QUAD);
    sound_effect(SFX_MOVE);
    rules += hear(&ms, &loud) == SFX_QUAD;
    sound_effect(SFX_HARD_DROP);
    sound_effect(SFX_LOCK);
    rules += hear(&ms, &loud) == SFX_HARD_DROP;
    if (rules != 2 || sound_refused) printf("WRONG: the one that plays of several, or %u refused\n", sound_refused);
    sound_close();
    in_close();
    printf("staxsfx: %u effects right, %u wrong\n", right, SFX_N - right);
    return right != SFX_N || rules != 2;
}
