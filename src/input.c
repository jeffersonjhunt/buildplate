/* input.c: the bridge from OODOS's input events to the engine's masks.
 *
 * input_open takes the keyboard and the gamepads with INO_TAKE (the game keeps the USB keyboard from the console while
 * it runs). input_poll drains the events waiting, non-blocking, and turns each key's down and up into an
 * engine_press or engine_release. A key pressed and released within one frame still reaches the pressed mask,
 * because the drain runs every frame.
 *
 * The key-to-action map is the player's (settings.h), by HID usage; the defaults are the spec's ("Controls and input").
 * Gamepad 0's buttons are the spec's, and can't be changed.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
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

static const uint32_t act[KA_N] = {
    ACT_LEFT, ACT_RIGHT, ACT_DOWN, ACT_HARD, ACT_ROT_CW, ACT_ROT_CCW, ACT_ROT_180, ACT_HOLD, ACT_PAUSE
};

static unsigned char down[KA_N][2];     /* which of the player's keys are down */

/* A key of the player's goes down or up. The actions it ends by going up: not one whose other key is still down. */
static uint32_t track(unsigned code, unsigned char to)
{
    uint32_t ends = 0;
    unsigned i, k;
    for (i = 0; i < KA_N; i++)
        for (k = 0; k < 2; k++)
            if (code && set.key[i][k] == code) {
                down[i][k] = to;
                if (!down[i][k ^ 1]) ends |= act[i];
            }
    return ends;
}

/* Gamepad 0's buttons, by bit (the USB card's PAD0: up, down, left, right, A, B, X, Y, L, R, Select, Start), in play and
 * in the menus. */
#define PAD_BUTTONS 12
static const uint32_t pad_act[PAD_BUTTONS] = {
    MK_UP | ACT_HARD, MK_DOWN | ACT_DOWN, MK_LEFT | ACT_LEFT, MK_RIGHT | ACT_RIGHT,
    MK_OK | ACT_ROT_CW, MK_BACK | ACT_ROT_CCW, 0, 0, ACT_HOLD, ACT_HOLD, 0, MK_START | ACT_PAUSE
};

static uint16_t pad;                    /* which of its buttons are down */

static uint32_t pad_action(uint16_t buttons)
{
    uint32_t a = 0;
    unsigned i;
    for (i = 0; i < PAD_BUTTONS; i++)
        if (buttons & 1u << i) a |= pad_act[i];
    return a;
}

/* What the player's keys that are down do. */
static uint32_t keys_hold(void)
{
    uint32_t a = 0;
    unsigned i;
    for (i = 0; i < KA_N; i++)
        if (down[i][0] || down[i][1]) a |= act[i];
    return a;
}

/* The pad's buttons now, and those that changed. An action the keyboard still holds goes on, as it does in input_poll
 * for a key let go while the pad holds. */
static void pad_event(struct engine *e, uint16_t now, uint16_t changed)
{
    uint16_t pressed = now & changed;
    uint16_t up = pad & ~now;

    pad = (pad & now) | pressed;
    if (up) engine_release(e, pad_action(up) & ~(pad_action(pad) | keys_hold()));
    if (pressed) {
        engine_press(e, pad_action(pressed));
        e->pressed |= ACT_ANY;
    }
}

void input_let_go(struct engine *e)
{
    memset(down, 0, sizeof down);
    pad = 0;
    e->held = 0;
}

/* What a key does: what it always does, and what the player has given it. */
static uint32_t key_action(unsigned code)
{
    uint32_t a = fixed_action(code);
    unsigned i;
    for (i = 0; i < KA_N; i++)
        if (code && (set.key[i][0] == code || set.key[i][1] == code)) a |= act[i];
    return a;
}

uint32_t input_time;
unsigned input_key;
int input_repeat;

unsigned input_open(int sound)
{
    return in_open(sound ? INK_KEY | INK_PAD | INK_SOUND : INK_KEY | INK_PAD, INO_TAKE);
}

void input_poll(struct engine *e)
{
    struct in_event ev[8];
    unsigned done, i;
    uint32_t does;

    input_key = 0;
    input_repeat = 0;
    while (in_read(ev, 8, 0, &done) == 0) {
        for (i = 0; i < done; i++) {
            /* Events were dropped before this one, a key's up perhaps among them: nothing is known to be held. */
            if (ev[i].flags & IEF_LOST) input_let_go(e);
            if (ev[i].kind == IEK_SOUND) sound_event(&ev[i]);
            if (ev[i].kind == IEK_PAD && ev[i].unit == 0) {
                if (ev[i].code & (uint16_t)ev[i].x) input_time = ev[i].time;
                pad_event(e, ev[i].code, (uint16_t)ev[i].x);
            }
            if (ev[i].kind != IEK_KEY) continue;
            does = key_action(ev[i].code);
            if (ev[i].flags & IEF_UP) {
                engine_release(e, (fixed_action(ev[i].code) | track(ev[i].code, 0)) & ~pad_action(pad));
            } else if (ev[i].flags & IEF_REPEAT) {
                /* The keyboard's own repeat is for the menus; in the game the engine's is the repeat. */
                does &= MK_UP | MK_DOWN | MK_LEFT | MK_RIGHT;
                e->pressed |= does;
                if (does) input_repeat = 1;
            } else {
                input_key = ev[i].code;
                input_time = ev[i].time;
                (void)track(ev[i].code, 1);
                engine_press(e, does);
                e->pressed |= ACT_ANY;
            }
        }
        if (done < 8) break;
    }
}
