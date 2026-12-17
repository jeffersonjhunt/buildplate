/* files.h: the game's data files, all in its bundle, STAX.APP. */
#ifndef STAX_FILES_H
#define STAX_FILES_H

/* Find the bundle: the first place that has STAX.UI. 0 if there is none. */
int files_find(void);

/* Open one of its files ("STAX.UI") to read. OODOS's error, or 0 and the handle, which the caller closes. */
unsigned files_open(const char *name, unsigned *fh);

/* Open one to write, empty, made if it isn't there. */
unsigned files_create(const char *name, unsigned *fh);

#endif
