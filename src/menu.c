/* menu.c: the menus and the settings' pages. Their places and colours are tools/ooe_mock640.py's.
 *
 * The arrows, Enter, Space and Esc work them, whatever keys the player has given the game's actions; on a gamepad, the
 * d-pad, A and B.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>
#include "stax.h"
#include "draw.h"
#include "input.h"
#include "menu.h"
#include "settings.h"
#include "sound.h"

#define C_BAR 0x311u                    /* behind the selected row */

/* Up and down through n rows, round at the ends. 1 if the cursor moved. */
static int move(int *cur, int n, uint32_t pressed)
{
    int was = *cur;
    if (pressed & MK_UP)   *cur = *cur == 0 ? n - 1 : *cur - 1;
    if (pressed & MK_DOWN) *cur = *cur == n - 1 ? 0 : *cur + 1;
    if (*cur == was) return 0;
    sound_effect(SFX_MENU_MOVE);
    return 1;
}

static int chose(int what)
{
    sound_effect(SFX_MENU_SELECT);
    return what;
}

/* ---- The title ---- */

int menu_title(struct screen *s, int show, uint32_t pressed, unsigned *job)
{
    static const char *const rows[4] = { "START JOB", "JOB", "SETTINGS", "QUIT" };
    static const unsigned char what[4] = { MENU_START, MENU_START, MENU_SETTINGS, MENU_QUIT };
    static int cur;
    static char foot[] = "HI SHIFT 00000000   (C) 2026 OOE";
    char b[3];
    int i, changed = show;

    if (show) {
        if (show == SHOW_FIRST) cur = 0;
        (void)draw_backdrop(s, 0, 0, 640, 480);
        (void)digits(foot + 9, hiscore, 8);
        foot[17] = ' ';
        (void)draw_footer(s, foot);
    }
    if (pressed & ACT_QUIT) return MENU_QUIT;
    if (pressed & MK_START) return chose(MENU_START);
    if (pressed & MK_OK) return chose(what[cur]);
    if (move(&cur, 4, pressed)) changed = 1;
    if (cur < 2 && pressed & (MK_LEFT | MK_RIGHT)) {
        if (pressed & MK_LEFT) *job = *job == 1 ? 10 : *job - 1;
        else *job = *job == 10 ? 1 : *job + 1;
        sound_effect(SFX_MENU_MOVE);
        changed = 1;
    }
    if (changed) {
        (void)draw_fill(s, 192, 328, 256, 92, C_PANEL);
        for (i = 0; i < 4; i++)
            (void)screen_text(s, 224, 334 + 22 * (unsigned)i, i == cur ? C_TEXT : C_LABEL, rows[i]);
        (void)screen_text(s, 200, 334 + 22 * (unsigned)cur, C_VALUE, ">");
        (void)screen_text(s, 288, 356, C_VALUE, digits(b, *job, 2));
        (void)screen_text(s, 336, 356, cur < 2 ? C_LABEL : C_LINE, "<>");
    }
    return MENU_NONE;
}

/* ---- The pause ---- */

/* Words over a picture: a dark edge all round, for the bright ones. Job 9's sun is nearly LINE HOLD's own colour. */
static void edged(struct screen *s, unsigned x, unsigned y, unsigned fg, const char *str)
{
    (void)screen_text(s, x - 2, y - 2, C_PANEL, str);
    (void)screen_text(s, x + 2, y - 2, C_PANEL, str);
    (void)screen_text(s, x - 2, y + 2, C_PANEL, str);
    (void)screen_text(s, x + 2, y + 2, C_PANEL, str);
    (void)screen_text(s, x, y, fg, str);
}

int menu_pause(struct screen *s, int show, uint32_t pressed)
{
    static const char *const rows[4] = { "RESUME", "RESTART", "SETTINGS", "QUIT" };
    static const unsigned char what[4] = { MENU_RESUME, MENU_RESTART, MENU_SETTINGS, MENU_QUIT };
    static int cur;
    int i, changed = show;

    if (show) {
        if (show == SHOW_FIRST) cur = 0;
        (void)draw_backdrop(s, 0, 0, 640, 480);
        edged(s, 248, 160, C_VALUE, "LINE HOLD");
        (void)draw_footer(s, "ESC RESUME   R RESTART   Q QUIT");
    }
    if (pressed & MK_BACK) return MENU_RESUME;
    if (pressed & MK_OK) return chose(what[cur]);
    if (move(&cur, 4, pressed)) changed = 1;
    else if (pressed & MK_ALL) pressed = 0;             /* a menu key, whatever else the player has made of it */
    else if (pressed & ACT_QUIT) return MENU_QUIT;
    else if (pressed & ACT_RESTART) return chose(MENU_RESTART);
    else if (pressed & ACT_PAUSE) return MENU_RESUME;
    if (changed) {
        if (!show) (void)draw_backdrop(s, 240, 200, 176, 100);
        for (i = 0; i < 4; i++) edged(s, 264, 208 + 24 * (unsigned)i, i == cur ? C_TEXT : C_LABEL, rows[i]);
        edged(s, 244, 208 + 24 * (unsigned)cur, C_VALUE, ">");
    }
    return MENU_NONE;
}

/* ---- The settings ---- */

enum { PG_MAIN = 0, PG_SPEED, PG_KEYS };
enum { R_GHOST = 0, R_MUSIC, R_MUSIC_VOL, R_EFFECTS, R_EFFECT_VOL, R_MASTER_VOL, R_BACKDROPS, R_SPEED, R_KEYS };

static const char *const titles[3] = { "SETTINGS", "SPEED", "KEYS" };
static const unsigned char counts[3] = { R_KEYS + 1, 2, KA_N + 1 };
static const unsigned char tops[3] = { 96, 104, 88 }, pitches[3] = { 34, 34, 32 };
static const char *const main_rows[] = {
    "GHOST", "MUSIC", "MUSIC VOL", "EFFECTS", "EFFECT VOL", "MASTER VOL", "BACKDROPS", "SPEED", "KEYS"
};
static const char *const speed_rows[] = { "DELAYED AUTO SHIFT", "AUTO REPEAT RATE" };
static const char *const key_rows[] = {
    "LEFT", "RIGHT", "SOFT DROP", "HARD DROP", "TURN RIGHT", "TURN LEFT", "TURN 180", "HOLD", "PAUSE", "RESET ALL"
};
static const char *const *const names[3] = { main_rows, speed_rows, key_rows };

static const char change[] = "^v SELECT  <> CHANGE  ESC BACK";
static const char *const feet[3] = { change, change, "ENTER SET   DEL CLEAR   ESC BACK" };

static int page, row;
static int col;                         /* KEYS: which of the two */
static int asking;                      /* KEYS: the next key pressed is the one */
static int opened;                      /* the page has had no arrow of its own: one still held from the last is not for it */

/* The setting a row of the first page changes, and how far it goes. */
static unsigned char *value(int r, unsigned char *max)
{
    *max = 1;
    switch (r) {
    case R_GHOST:     return &set.ghost;
    case R_MUSIC:     return &set.music;
    case R_EFFECTS:   return &set.effects;
    case R_BACKDROPS: return &set.backdrops;
    }
    *max = VOL_MAX;
    switch (r) {
    case R_MUSIC_VOL:  return &set.music_vol;
    case R_EFFECT_VOL: return &set.effect_vol;
    case R_MASTER_VOL: return &set.master_vol;
    }
    return 0;
}

/* A key's name by its HID usage, six letters at most: what the face has no letter for is spelt. */
static const char *key_name(unsigned code)
{
    static const char *const from_enter[] = {           /* $28 on */
        "ENTER", "ESC", "BKSP", "TAB", "SPACE", "-", "=", "LBRKT", "RBRKT", "BSLASH", "HASH", "SEMI", "'", "GRAVE",
        "COMMA", ".", "/", "CAPS"
    };
    static const char *const from_print[] = {           /* $46 on */
        "PRINT", "SCROLL", "BREAK", "INS", "HOME", "PGUP", "DEL", "END", "PGDN", "RIGHT", "LEFT", "DOWN", "UP",
        "NUM", "PAD /", "PADMUL", "PAD -", "PADADD", "PADENT"
    };
    static const char *const from_ctrl[] = {            /* $E0 on */
        "LCTRL", "LSHIFT", "LALT", "LMETA", "RCTRL", "RSHIFT", "RALT", "RMETA"
    };
    static const char hex[] = "0123456789ABCDEF";
    static char b[8];

    if (code == 0) return "-";
    if (code >= 0x28 && code <= 0x39) return from_enter[code - 0x28];
    if (code >= 0x46 && code <= 0x58) return from_print[code - 0x46];
    if (code >= 0xE0 && code <= 0xE7) return from_ctrl[code - 0xE0];
    b[1] = 0;
    if (code >= 0x04 && code <= 0x1D) {
        b[0] = (char)('A' + (code - 0x04));
    } else if (code >= 0x1E && code <= 0x27) {
        b[0] = (char)('0' + (code - 0x1D) % 10);
    } else if (code >= 0x3A && code <= 0x45) {
        b[0] = 'F';
        (void)digits(b + 1, code - 0x39, code < 0x43 ? 1 : 2);
    } else if (code >= 0x59 && code <= 0x62) {
        strcpy(b, "PAD 0");
        b[4] = (char)('0' + (code - 0x58) % 10);
    } else {
        strcpy(b, "KEY 00");
        b[4] = hex[code >> 4 & 15];
        b[5] = hex[code & 15];
    }
    return b;
}

/* "   C HOLD", after what is there: the first of the action's keys, or nothing if it has none. */
static void add_key(char *to, unsigned action, const char *what)
{
    unsigned code = set.key[action][0] ? set.key[action][0] : set.key[action][1];
    if (code == 0) return;
    strcat(to, "   ");
    strcat(to, key_name(code));
    strcat(to, what);
}

const char *menu_play_keys(void)
{
    static char b[40];
    strcpy(b, "ESC PAUSE");
    add_key(b, KA_HOLD, " HOLD");
    add_key(b, KA_HARD, " DROP");
    return b;
}

static void draw_row(struct screen *s, int r)
{
    unsigned y = tops[page] + pitches[page] * (unsigned)r, i;
    int sel = r == row;
    unsigned fg = sel ? C_VALUE : C_TEXT;
    unsigned char max, *v;
    char b[6];

    (void)draw_fill(s, 104, y - 8, 432, 31, sel ? C_BAR : C_PANEL);
    (void)screen_text(s, page == PG_MAIN ? 144 : 112, y, sel ? C_TEXT : C_LABEL, names[page][r]);
    if (page == PG_MAIN) {
        if (sel) (void)screen_text(s, 120, y, C_VALUE, ">");
        v = value(r, &max);
        if (v == 0) {
            (void)screen_text(s, 352, y, fg, "CHANGE");
        } else if (max == 1) {
            (void)screen_text(s, 352, y, fg, *v ? "ON" : "OFF");
        } else {
            for (i = 0; i < VOL_MAX; i++)
                (void)draw_fill(s, 352 + 16 * i, y, 12, 14, i < *v ? C_VALUE : C_LINE);
        }
    } else if (page == PG_SPEED) {
        (void)digits(b, r == 0 ? set.das : set.arr, 2);
        strcpy(b + 2, " FR");
        (void)screen_text(s, 432, y, fg, b);
    } else if (r < KA_N) {
        for (i = 0; i < 2; i++) {
            int at = sel && (int)i == col;
            unsigned code = set.key[r][i];
            if (at) (void)screen_text(s, 294 + 120 * i, y, C_VALUE, ">");
            (void)screen_text(s, 312 + 120 * i, y, at ? C_VALUE : code ? C_TEXT : C_LINE,
                              at && asking ? "KEY" : key_name(code));
        }
    }
}

/* SPEED: what the selected row means. */
static void draw_help(struct screen *s)
{
    static const char *const help[2][3] = {
        { "HOW LONG LEFT OR RIGHT IS", "HELD BEFORE THE PIECE", "STARTS TO SLIDE." },
        { "THE TIME BETWEEN STEPS AS", "IT SLIDES. 00 FR GOES", "STRAIGHT TO THE WALL." }
    };
    unsigned i;
    (void)draw_fill(s, 104, 216, 432, 76, C_PANEL);
    for (i = 0; i < 3; i++) (void)screen_text(s, 112, 220 + 26 * i, C_LABEL, help[row][i]);
}

static void draw_page(struct screen *s)
{
    int r;
    (void)draw_backdrop(s, 80, 48, 480, 2);             /* where the last page's title stood out */
    (void)draw_wide_panel(s, 80, 48, 480, 384, titles[page]);
    for (r = 0; r < counts[page]; r++) draw_row(s, r);
    if (page == PG_SPEED) {
        draw_help(s);
        (void)screen_text(s, 112, 324, C_LABEL, "60 FR IS ONE SECOND.");
    }
    (void)draw_footer(s, feet[page]);
}

static void open_page(struct screen *s, int p, int r)
{
    page = p;
    row = r;
    col = 0;
    opened = 1;
    draw_page(s);
}

/* The key goes to the selected place, and from any other it had. */
static void give_key(unsigned code)
{
    unsigned a, i;
    for (a = 0; a < KA_N; a++)
        for (i = 0; i < 2; i++)
            if (set.key[a][i] == code) set.key[a][i] = 0;
    set.key[row][col] = (unsigned char)code;
}

/* One step of a value, to lo or hi at the ends. 1 if it changed. */
static int nudge(unsigned char *v, unsigned char lo, unsigned char hi, uint32_t pressed)
{
    unsigned char was = *v;
    if (pressed & MK_LEFT && *v > lo) (*v)--;
    if (pressed & MK_RIGHT && *v < hi) (*v)++;
    return *v != was;
}

/* once: what was pressed, without the sides' repeats, which are for the values that go up and down. */
static void main_keys(struct screen *s, uint32_t pressed, uint32_t once)
{
    unsigned char max, *v = value(row, &max);

    if (v == 0) {
        if (once & (MK_OK | MK_RIGHT)) {
            sound_effect(SFX_MENU_SELECT);
            open_page(s, row == R_SPEED ? PG_SPEED : PG_KEYS, 0);
        }
        return;
    }
    if (max == 1) {
        if (!(once & (MK_OK | MK_LEFT | MK_RIGHT))) return;
        *v ^= 1;
    } else if (!nudge(v, 0, max, pressed)) {
        return;
    }
    sound_set(&set);
    sound_effect(SFX_MENU_MOVE);
    draw_row(s, row);
}

static void speed_keys(struct screen *s, uint32_t pressed)
{
    if (row == 0 ? nudge(&set.das, DAS_MIN, DAS_MAX, pressed) : nudge(&set.arr, 0, ARR_MAX, pressed)) {
        sound_effect(SFX_MENU_MOVE);
        draw_row(s, row);
    }
}

static void keys_keys(struct screen *s, uint32_t pressed)
{
    if (row == KA_N) {
        if (pressed & MK_OK) {
            settings_keys_default();
            sound_effect(SFX_MENU_SELECT);
            draw_page(s);
        }
        return;
    }
    if (pressed & MK_OK) {
        asking = 1;
        sound_effect(SFX_MENU_SELECT);
        draw_row(s, row);
        (void)draw_footer(s, "PRESS THE KEY   ESC CANCEL");
    } else if (pressed & MK_CLEAR) {
        set.key[row][col] = 0;
        sound_effect(SFX_MENU_MOVE);
        draw_row(s, row);
    } else if (pressed & (MK_LEFT | MK_RIGHT)) {
        col ^= 1;
        sound_effect(SFX_MENU_MOVE);
        draw_row(s, row);
    }
}

int menu_settings(struct screen *s, int show, uint32_t pressed)
{
    int was = row;
    uint32_t once;

    if (show) {
        (void)draw_backdrop(s, 0, 0, 640, 480);
        (void)draw_header(s);
        asking = 0;
        open_page(s, PG_MAIN, 0);
        return MENU_NONE;
    }
    if (asking) {
        if (input_key == 0 && !(pressed & MK_BACK)) return MENU_NONE;   /* the pad's B cancels; no other button does */
        asking = 0;
        if (!(pressed & MK_BACK)) give_key(input_key);
        sound_effect(SFX_MENU_SELECT);
        draw_page(s);                   /* another row may have lost it */
        return MENU_NONE;
    }
    if (pressed & MK_BACK) {
        sound_effect(SFX_MENU_SELECT);
        if (page == PG_MAIN) return MENU_BACK;
        open_page(s, PG_MAIN, page == PG_SPEED ? R_SPEED : R_KEYS);
        return MENU_NONE;
    }
    if (!input_repeat) {
        if (pressed & (MK_UP | MK_DOWN | MK_LEFT | MK_RIGHT)) opened = 0;
    } else if (opened) {
        pressed &= ~(uint32_t)(MK_UP | MK_DOWN | MK_LEFT | MK_RIGHT);
    }
    once = input_repeat ? pressed & ~(uint32_t)(MK_LEFT | MK_RIGHT) : pressed;
    if (move(&row, counts[page], pressed)) {
        draw_row(s, was);
        draw_row(s, row);
        if (page == PG_SPEED) draw_help(s);
        return MENU_NONE;
    }
    if (page == PG_MAIN) main_keys(s, pressed, once);
    else if (page == PG_SPEED) speed_keys(s, pressed);
    else keys_keys(s, once);
    return MENU_NONE;
}
