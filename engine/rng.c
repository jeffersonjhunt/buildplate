/* rng.c: the 16-bit xorshift PRNG and the 7-bag randomizer.
 *
 * The PRNG is xorshift16: the state is never 0 (a 0 state would lock the generator). Each call mixes the state
 * and returns the new value. The arithmetic is in uint32_t with per-step masking so the sequence is the same
 * on every target (the W65C816's cc65 and a native gcc). The 7-bag shuffles all 7 pieces (Fisher-Yates) and
 * deals them in order, refilling when empty. Each index is picked by rejection sampling from 16-bit values so
 * there is no modulo bias.
 *
 * MIT licence: see TRADEMARKS.md. */
#include "stax.h"
#include <stdint.h>

/* xorshift16: returns a new 16-bit value, the state is updated. The state must never be 0.
 * Shifts 7, 9, 8: a full-period triple for 16 bits, so every nonzero state is visited once in 65,535 calls.
 * (13, 17, 5 is the 32-bit triple: in 16 bits its right shift does nothing and the cycle is a few values.)
 * The state is masked to 16 bits after each step, so the sequence is the same on the card and natively. */
unsigned short xorshift16(unsigned short *state)
{
    uint32_t x = *state;
    x ^= x << 7;
    x &= 0xFFFF;
    x ^= x >> 9;
    x ^= x << 8;
    x &= 0xFFFF;
    *state = (unsigned short)x;
    return (unsigned short)x;
}

/* Pick a random index in [0, n) by rejection sampling. limit is the largest multiple of n that is <= 65536;
 * values >= limit are rejected so that each residue 0..n-1 is equally likely. Exercised with n in 2..7
 * (the Fisher-Yates swap indices). The arithmetic is in uint32_t because 65536 overflows a 16-bit unsigned. */
static unsigned bag_index(unsigned short *rng, unsigned n)
{
    uint32_t limit;
    unsigned short v;
    limit = (65536u / (uint32_t)n) * (uint32_t)n;
    for (;;) {
        v = xorshift16(rng);
        if ((uint32_t)v < limit) return (unsigned)(v % n);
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
 * Returns a piece type 1-7. A *bag_left > 7 (a caller error) is clamped so the deal never reads bag[] out of
 * bounds. */
unsigned char bag_next(unsigned short *rng, unsigned char *bag, int *bag_left)
{
    unsigned char p;
    if (*bag_left <= 0) {
        bag_init(rng, bag);
        *bag_left = 7;
    }
    if (*bag_left > 7) *bag_left = 7;
    p = bag[*bag_left - 1];
    (*bag_left)--;
    return p;
}
