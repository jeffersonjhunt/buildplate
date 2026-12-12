/* rng.c: the 16-bit xorshift PRNG and the 7-bag randomizer.
 *
 * The PRNG is xorshift16: the state is never 0 (a 0 state would lock the generator). Each call mixes the state
 * and returns the new value. The 7-bag shuffles all 7 pieces (Fisher-Yates) and deals them in order, refilling
 * when empty. Each index is picked by rejection sampling from 16-bit values so there is no modulo bias.
 *
 * MIT licence: see TRADEMARKS.md. */
#include "stax.h"

/* xorshift16: returns a new 16-bit value, the state is updated. The state must never be 0.
 * The shifts are done in unsigned long (16-bit on the W65C816's cc65, so promote to avoid the
 * shift-count warning). Actually cc65's unsigned short is 16-bit and shifting by 17 is UB, so
 * we use unsigned int which is 16-bit too... we need to be careful. The standard xorshift16
 * uses shifts of 13, 17, and 5. On a 16-bit type, >> 17 is >> 1. That's wrong.
 *
 * The fix: do the arithmetic in 32-bit. cc65's unsigned long is 32-bit. */
unsigned short xorshift16(unsigned short *state)
{
    unsigned long x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    x &= 0xFFFF;
    if (x == 0) x = 1;   /* force nonzero */
    *state = (unsigned short)x;
    return (unsigned short)x;
}

/* Pick a random index in [0, n) by rejection sampling. For n=7, the bound is 9362*7=65534; reject values >= 65534.
 * The arithmetic is in unsigned long (32-bit) because 65536 overflows a 16-bit unsigned. */
static unsigned bag_index(unsigned short *rng, unsigned n)
{
    unsigned long limit;
    unsigned short v;
    limit = (65536UL / (unsigned long)n) * (unsigned long)n;
    for (;;) {
        v = xorshift16(rng);
        if ((unsigned long)v < limit) return (unsigned)(v % n);
    }
}

/* Shuffle the bag (Fisher-Yates) using rejection sampling for each swap index. */
void bag_init(unsigned short *rng, unsigned char *bag)
{
    unsigned i, j;
    for (i = 0; i < 7; i++) bag[i] = (unsigned char)(i + 1);
    for (i = 6; i > 0; i--) {
        j = bag_index(rng, (unsigned)(i + 1));
        {
            unsigned char t = bag[i];
            bag[i] = bag[j];
            bag[j] = t;
        }
    }
}

/* Deal the next piece from the bag. *bag_left is the count remaining; when it reaches 0 the bag is refilled.
 * Returns a piece type 1-7. */
unsigned char bag_next(unsigned short *rng, unsigned char *bag, int *bag_left)
{
    unsigned char p;
    if (*bag_left <= 0) {
        bag_init(rng, bag);
        *bag_left = 7;
    }
    p = bag[*bag_left - 1];
    (*bag_left)--;
    return p;
}
