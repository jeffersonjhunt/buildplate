/* staxhold.c: STAXHOLD, another program that has the sound card, so that the game's snd_open is refused
 * (test/held.test). Run it in the background; it never ends.
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <os.h>

int main(void)
{
    if (snd_open()) {
        printf("staxhold: error: no sound card\n");
        return 1;
    }
    printf("staxhold: the card is held\n");
    for (;;) tm_sleep(1000);
}
