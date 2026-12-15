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

/* For other dialogs: a window of inner size w x h at left, top (-1: centred),
   the main window's busy pointer, and dropping input it got meanwhile. */
struct Gadget;
struct Window;
struct Window *dialog_window(const char *title, short w, short h, struct Gadget *glist, short left,
                             short top);
void dialog_busy(int on);
void dialog_drop_input(void);

#endif
