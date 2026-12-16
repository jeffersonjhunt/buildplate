/* input.c: the bridge from OODOS's input events to the engine's masks.
 *
 * input_open takes the keyboard with INK_KEY|INO_TAKE (the game keeps the USB keyboard from the console while it
 * runs). input_poll drains the events waiting, non-blocking, and turns each key's down and up into an
 * engine_press or engine_release. A key pressed and released within one frame still reaches the pressed mask,
 * because the drain runs every frame.
 *
 * The key-to-action map is the spec's ("Controls and input"), by HID usage.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <os.h>
#include "engine.h"
#include "input.h"
#include "sound.h"

/* The keyboard's HID usages, as the OO-2 emulator's USB card sends them (ooe-6502's headless KEY_NAMES and key_of:
 * a letter is $04 + its alphabet position, the arrows $4F-$52, space $2C, esc $29). A key's usage is the same on
 * its down and up events, so the map is by usage alone (the up event carries no character). */
enum {
    HID_RIGHT = 0x4F,
    HID_LEFT  = 0x50,
    HID_DOWN  = 0x51,
    HID_UP    = 0x52,
    HID_SPACE = 0x2C,
    HID_ESC   = 0x29,
    HID_X     = 0x04 + 23,  /* 'x' */
    HID_Z     = 0x04 + 25,  /* 'z' */
    HID_C     = 0x04 + 2,   /* 'c' */
    HID_P     = 0x04 + 15,  /* 'p' */
    HID_A     = 0x04,       /* 'a' */
    HID_Q     = 0x04 + 16,  /* 'q' */
    HID_R     = 0x04 + 17,  /* 'r' */
    HID_LSHIFT = 0xE1,
};

/* A key's action, from its HID usage (the same on down and up). */
static uint32_t key_action(const struct in_event *ev)
{
    switch (ev->code) {
    case HID_LEFT:  return ACT_LEFT;
    case HID_RIGHT: return ACT_RIGHT;
    case HID_DOWN:  return ACT_DOWN;
    case HID_SPACE: return ACT_HARD;
    case HID_UP:
    case HID_X:     return ACT_ROT_CW;
    case HID_Z:     return ACT_ROT_CCW;
    case HID_A:     return ACT_ROT_180;
    case HID_LSHIFT:
    case HID_C:     return ACT_HOLD;
    case HID_ESC:
    case HID_P:     return ACT_PAUSE;
    case HID_R:     return ACT_RESTART;
    case HID_Q:     return ACT_QUIT;
    default:        return 0;
    }
}

uint32_t input_time;

unsigned input_open(int sound)
{
    return in_open(sound ? INK_KEY | INK_SOUND : INK_KEY, INO_TAKE);
}

void input_poll(struct engine *e)
{
    struct in_event ev[8];
    unsigned done, i;
    uint32_t act;
    while (in_read(ev, 8, 0, &done) == 0) {
        for (i = 0; i < done; i++) {
            /* Events were dropped before this one, a key's up perhaps among them: nothing is known to be held. */
            if (ev[i].flags & IEF_LOST) e->held = 0;
            if (ev[i].kind == IEK_SOUND) sound_event(&ev[i]);
            if (ev[i].kind != IEK_KEY) continue;
            if (!(ev[i].flags & (IEF_UP | IEF_REPEAT))) e->pressed |= ACT_ANY;
            act = key_action(&ev[i]);
            if (!act) continue;
            if (ev[i].flags & IEF_UP)
                engine_release(e, act);
            else if (!(ev[i].flags & IEF_REPEAT))
            {
                input_time = ev[i].time;
                engine_press(e, act);
            }
            /* IEF_REPEAT: the keyboard's own repeat; the engine's DAS/ARR is the repeat, so these are dropped. */
        }
        if (done < 8) break;
    }
}
