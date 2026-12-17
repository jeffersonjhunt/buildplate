/* input.h: the bridge from OODOS's input events to the engine's masks.
 *
 * input.c reads in_read's events (the keyboard's keys and gamepad 0's buttons, with INO_TAKE) and turns each one's down
 * and up into an engine_press or engine_release. Which key (its HID usage) does what is the player's, from settings.h,
 * but for the few that are fixed. The pad's buttons are all fixed.
 *
 * The engine's actions and masks are in engine.h; this file owns only the key-to-action table and the event loop. */
#ifndef STAX_INPUT_H
#define STAX_INPUT_H

#include "engine.h"

/* The menus' keys, above the engine's actions in the same masks; the engine knows nothing of them. */
#define MK_UP     0x00010000uL
#define MK_DOWN   0x00020000uL
#define MK_LEFT   0x00040000uL
#define MK_RIGHT  0x00080000uL
#define MK_OK     0x00100000uL
#define MK_BACK   0x00200000uL
#define MK_CLEAR  0x00400000uL
#define MK_ALL    0x007F0000uL
#define MK_START  0x00800000uL           /* the pad's Start, which also pauses: at the title and LINE STOP */

/* Open the input device (the keyboard and the gamepads, with INO_TAKE so the game keeps the USB keyboard from the console), and with
 * sound the sound card's events in its queue too. Returns OODOS's error, 0 on success; the caller closes it with
 * in_close. */
unsigned input_open(int sound);

/* Drain the events waiting and update the engine's held and pressed masks. Non-blocking: it reads whatever is
 * there now, so a key or button pressed and released within one frame still reaches the pressed mask (the tap test). The
 * sound card's events go to sound_event. */
void input_poll(struct engine *e);

/* When the last press of a key or button happened (the event's own milliseconds): part of a new game's seed. */
extern uint32_t input_time;

/* The last key that went down in input_poll's last call, its HID usage, or 0: for giving it to an action. */
extern unsigned input_key;

/* An arrow in the last call was the keyboard's repeat, not a press. */
extern int input_repeat;

/* Nothing is held, whatever keys and buttons are down. */
void input_let_go(struct engine *e);

#endif
