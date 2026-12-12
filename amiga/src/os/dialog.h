/* Modal dialogs on the app's screen (see dialog.c). Texts are Latin-1. */
#ifndef C64PAD_DIALOG_H
#define C64PAD_DIALOG_H

#include <stddef.h>

/* A line of text, starting from buf. Returns 1 with buf set, trimmed of
   spaces (Return or OK), 0 if cancelled. Empty text is refused unless
   allow_empty. */
int prompt_text(const char *title, const char *label, char *buf, size_t size, int allow_empty);

/* One of n items (double-click, Return or the ok button picks it). Returns
   its index, or -1 if cancelled. label may be NULL. */
int choose_item(const char *title, const char *label, const char *const *items, int n,
                int initial, const char *ok);

#endif
