/* sound.h: the game's music. Each job's song is a .sid file, handed to the sound card as it is: the card plays it.
 *
 * Without a sound card, or with it held by another program, or a song's file missing, all of these do nothing. */
#ifndef STAX_SOUND_H
#define STAX_SOUND_H

#include <os.h>

/* Take the sound card and load the songs. 1 if the card is ours: its events are then worth having. */
int sound_open(void);

/* Silence, and the card given back. */
void sound_close(void);

/* A job's song from its start, in place of the one playing. Past the 10th, the 10th's. */
void sound_job(unsigned job);

void sound_pause(void);
void sound_resume(void);
void sound_stop(void);

/* The songs' volume, 0-10. */
void sound_volume(unsigned vol);

/* One of the card's events, from the input queue. */
void sound_event(const struct in_event *ev);

/* The songs started so far: the exit line's count, for the tests. */
extern unsigned sound_tunes;

#endif
