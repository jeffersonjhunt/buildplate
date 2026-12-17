/* files.c: where the game's data files are.
 *
 * The shell finds STAX in the current folder, then in SYSTEM:/System/Commands, and OODOS does not tell a program
 * where it was found, so the game looks in the same places (as EDIT does).
 *
 * MIT licence: see TRADEMARKS.md. */
#include <string.h>
#include <os.h>
#include "files.h"

/* The bundle's folder, with its '/'. */
static const char *bundle;

static unsigned open_as(const char *name, unsigned mode, unsigned *fh)
{
    static char path[64];
    strcpy(path, bundle);
    strcat(path, name);
    return fs_open(path, mode, fh);
}

unsigned files_open(const char *name, unsigned *fh)
{
    return open_as(name, FSO_READ, fh);
}

unsigned files_create(const char *name, unsigned *fh)
{
    return open_as(name, FSO_WRITE | FSO_CREATE | FSO_TRUNC, fh);
}

int files_find(void)
{
    static const char *const places[2] = { "STAX.APP/", "SYSTEM:/System/Commands/STAX.APP/" };
    unsigned i, fh;
    for (i = 0; i < 2; i++) {
        bundle = places[i];
        if (files_open("STAX.UI", &fh) == 0) {
            fs_close(fh);
            return 1;
        }
    }
    return 0;
}
