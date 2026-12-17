/* menu.h: the title's menu, the pause's, and the settings' pages. Each is called once a frame with the keys just pressed,
 * draws what changed, and says what was chosen. */
#ifndef STAX_MENU_H
#define STAX_MENU_H

#include "engine.h"
#include "screen.h"

/* What was chosen. */
enum { MENU_NONE = 0, MENU_START, MENU_RESUME, MENU_RESTART, MENU_SETTINGS, MENU_QUIT, MENU_BACK };

/* show: draw all of it, over the backdrop. */
enum { SHOW_NO = 0, SHOW_FIRST, SHOW_AGAIN };       /* it stands; its first time, the cursor at the top; come back to */

/* The title. job is the one to start at, 1-10. */
int menu_title(struct screen *s, int show, uint32_t pressed, unsigned *job);

/* LINE HOLD: nothing of the game shows, only the picture. */
int menu_pause(struct screen *s, int show, uint32_t pressed);

/* The settings (settings.h's set), and their SPEED and KEYS pages. What is changed counts at once; MENU_BACK when the
 * player leaves, and saving them is the caller's. */
int menu_settings(struct screen *s, int show, uint32_t pressed);

/* The play screen's foot, with the keys the player has for them: "ESC PAUSE   C HOLD   SPACE DROP". */
const char *menu_play_keys(void);

#endif
