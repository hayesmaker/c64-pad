/* Modal dialogs on the bottom screen, over the current page. */
#ifndef C64PAD_DIALOG_H
#define C64PAD_DIALOG_H

#include <stddef.h>
#include <stdint.h>

#include "os/ui.h"

/* A message and buttons ("Save|Don't save|Cancel"): returns the chosen
   button from 1, or 0 for B (or the system closing the app). */
int ask(const char *msg, const char *buttons);
void message(const char *msg);

/* A list to pick from: returns the index, or -1 for B. `current` is
   highlighted first (-1: the first item). */
int choose(const char *title, const char *const *items, int n, int current);
/* choose, with the items whose `off` is set greyed: they can't be picked. */
int choose_enabled(const char *title, const char *const *items, const unsigned char *off, int n, int current);

/* The 16 C64 colours of a palette (0xRRGGBB) to pick from: returns 0-15,
   COLOUR_NONE for the "none_label" button (when not NULL), or -1 for B.
   Colours from `limit` up are greyed out (a multicolour char's 0-7). */
#define COLOUR_NONE 16
int choose_colour(const char *title, const uint32_t rgb[16], int current, int limit,
                  const char *none_label);

/* The system keyboard. initial and out are UTF-8; returns 1 for OK. */
int prompt(const char *hint, const char *initial, char *out, size_t size, int max_chars,
           int multiline);

#endif
