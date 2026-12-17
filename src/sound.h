/* sound.h: the game's music and effects. Each job's song is a .sid file, handed to the sound card as it is; the
 * effects are samples in the card's bank, played from its wave table (the ES5503). The card plays both.
 *
 * Without a sound card, or with it held by another program, or a file missing, all of these do nothing. */
#ifndef STAX_SOUND_H
#define STAX_SOUND_H

#include <os.h>
#include "sfx.h"
#include "settings.h"

/* Take the sound card and load the songs and the bank. 1 if the card is ours: its events are then worth having. */
int sound_open(void);

/* Silence, and the card given back. */
void sound_close(void);

/* A job's song from its start, in place of the one playing. Past the 10th, the 10th's. It plays on while the game is
 * paused. */
void sound_job(unsigned job);

void sound_stop(void);

/* Any song there is, for the title. */
void sound_any(void);

/* The player's volumes, and the music and the effects on or off. Music turned off stops the song; turned on again, the
 * song that would be playing starts. */
void sound_set(const struct settings *s);

/* One of the card's events, from the input queue. */
void sound_event(const struct in_event *ev);

/* Ask for an effect (SFX_) this frame, and play what was asked for: one a frame, the one of the highest priority, and
 * of the same the first. One the card refuses is dropped. */
void sound_effect(unsigned sfx);
void sound_frame(void);

/* For the tests: the songs started so far, the effects started, of each kind, and the effects refused. */
extern unsigned sound_tunes, sound_refused;
extern unsigned sound_effects[SFX_N];

#endif
