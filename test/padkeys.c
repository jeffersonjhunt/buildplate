/* padkeys.c: a gamepad for the tests. oo2-test can press keys but has no gamepad, so in STAX-P the game's in_open and
 * in_read are these: F1 to F12 down and up come as IEK_PAD events for gamepad 0, in the order of its bits (up, down,
 * left, right, A, B, X, Y, L, R, Select, Start), as OODOS makes them. Only if the game asked for INK_PAD. What OODOS
 * does with a real pad is its own tests' to check.
 *
 * MIT licence: see TRADEMARKS.md. */
#undef in_open
#undef in_read
#include <os.h>

#define F1 0x3Au                        /* HID usages: F1 to F12 are $3A to $45 */

static int wanted;
static uint16_t buttons;

unsigned pad_in_open(unsigned kinds, unsigned flags)
{
    wanted = (kinds & INK_PAD) != 0;
    return in_open(kinds, flags);
}

unsigned pad_in_read(struct in_event *buf, unsigned max, unsigned flags, unsigned *done)
{
    unsigned e, i, n, out = 0;
    uint16_t bit;

    do {
        e = in_read(buf, max, flags, &n);
        if (e) return e;
        for (i = 0; i < n; i++) {
            if (buf[i].kind == IEK_KEY && buf[i].code >= F1 && buf[i].code < F1 + 12) {
                if (!wanted || buf[i].flags & IEF_REPEAT) continue;
                bit = 1u << (buf[i].code - F1);
                if (buf[i].flags & IEF_UP) buttons &= ~bit;
                else buttons |= bit;
                buf[i].kind = IEK_PAD;
                buf[i].flags &= IEF_LOST;
                buf[i].unit = 0;
                buf[i].code = buttons;
                buf[i].x = (int16_t)bit;
            }
            buf[out++] = buf[i];
        }
    } while (n && !out);                /* all of them dropped: the ones after */
    *done = out;
    return 0;
}
