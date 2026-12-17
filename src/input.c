/* input.c: the bridge from OODOS's input events to the engine's masks.
 *
 * input_open takes the keyboard with INK_KEY|INO_TAKE (the game keeps the USB keyboard from the console while it
 * runs). input_poll drains the events waiting, non-blocking, and turns each key's down and up into an
 * engine_press or engine_release. A key pressed and released within one frame still reaches the pressed mask,
 * because the drain runs every frame.
 *
 * The key-to-action map is the player's (settings.h), by HID usage; the defaults are the spec's ("Controls and input").
 *
 * MIT licence: see TRADEMARKS.md. */
#include <os.h>
#include "engine.h"
#include "input.h"
#include "settings.h"
#include "sound.h"

/* The keys that always do the same, by HID usage: the menus', Esc to pause, R and Q. A key's usage is the same on its
 * down and up events (the up event carries no character). */
static uint32_t fixed_action(unsigned code)
{
    switch (code) {
    case 0x52: return MK_UP;                    /* the arrows */
    case 0x51: return MK_DOWN;
    case 0x50: return MK_LEFT;
    case 0x4F: return MK_RIGHT;
    case 0x28:                                  /* Enter, the keypad's, Space */
    case 0x58:
    case 0x2C: return MK_OK;
    case 0x29: return MK_BACK | ACT_PAUSE;      /* Esc */
    case 0x2A:                                  /* Backspace, Delete */
    case 0x4C: return MK_CLEAR;
    case 0x15: return ACT_RESTART;              /* R */
    case 0x14: return ACT_QUIT;                 /* Q */
    default:   return 0;
    }
}

/* What a key does: what it always does, and what the player has given it. */
static uint32_t key_action(unsigned code)
{
    static const uint32_t act[KA_N] = {
        ACT_LEFT, ACT_RIGHT, ACT_DOWN, ACT_HARD, ACT_ROT_CW, ACT_ROT_CCW, ACT_ROT_180, ACT_HOLD, ACT_PAUSE
    };
    uint32_t a = fixed_action(code);
    unsigned i;
    for (i = 0; i < KA_N; i++)
        if (code && (set.key[i][0] == code || set.key[i][1] == code)) a |= act[i];
    return a;
}

uint32_t input_time;
unsigned input_key;

unsigned input_open(int sound)
{
    return in_open(sound ? INK_KEY | INK_SOUND : INK_KEY, INO_TAKE);
}

void input_poll(struct engine *e)
{
    struct in_event ev[8];
    unsigned done, i;
    uint32_t act;

    input_key = 0;
    while (in_read(ev, 8, 0, &done) == 0) {
        for (i = 0; i < done; i++) {
            /* Events were dropped before this one, a key's up perhaps among them: nothing is known to be held. */
            if (ev[i].flags & IEF_LOST) e->held = 0;
            if (ev[i].kind == IEK_SOUND) sound_event(&ev[i]);
            if (ev[i].kind != IEK_KEY) continue;
            act = key_action(ev[i].code);
            if (ev[i].flags & IEF_UP) {
                engine_release(e, act);
            } else if (ev[i].flags & IEF_REPEAT) {
                /* The keyboard's own repeat is for the menus; in the game the engine's is the repeat. */
                e->pressed |= act & (MK_UP | MK_DOWN | MK_LEFT | MK_RIGHT);
            } else {
                input_key = ev[i].code;
                input_time = ev[i].time;
                engine_press(e, act);
                e->pressed |= ACT_ANY;
            }
        }
        if (done < 8) break;
    }
}
