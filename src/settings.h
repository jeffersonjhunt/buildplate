/* settings.h: what the player can set, and the high score: the two files the game writes, SETTINGS.DAT and HISCORE.DAT,
 * in its bundle. */
#ifndef STAX_SETTINGS_H
#define STAX_SETTINGS_H

#include <stdint.h>

/* The actions a key can be given to, in the KEYS page's order. */
enum {
    KA_LEFT = 0, KA_RIGHT, KA_DOWN, KA_HARD, KA_ROT_CW, KA_ROT_CCW, KA_ROT_180, KA_HOLD, KA_PAUSE,
    KA_N
};

/* All of it bytes, as the file has them. */
struct settings {
    unsigned char ghost, music, effects, backdrops;     /* 0 off, 1 on */
    unsigned char master_vol, music_vol, effect_vol;    /* 0-10 */
    unsigned char das, arr;                             /* frames: the delay before a held key repeats, and between */
    unsigned char key[KA_N][2];                         /* each action's two keys, HID usages, 0 for none */
};

#define VOL_MAX 10u
#define DAS_MIN 3u
#define DAS_MAX 18u
#define ARR_MAX 6u

extern struct settings set;         /* the ones in force */
extern uint32_t hiscore;

void settings_keys_default(void);

/* Both files read; a missing, short or damaged one leaves the defaults, or no high score. Once, after files_find. */
void settings_load(void);

/* Write them. A failure is told once on the errors stream, and the game goes on. */
void settings_save(void);
void hiscore_save(uint32_t score);

#endif
