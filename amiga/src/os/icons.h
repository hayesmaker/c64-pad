/*
 * Workbench icons: projects saved with an icon, so a double-click opens
 * them in C64-Pad, and the project a start was given (an icon's or a CLI
 * argument).
 */
#ifndef C64PAD_OS_ICONS_H
#define C64PAD_OS_ICONS_H

/* After saving `path`: gives it an icon if it has none (Settings > Save
   icons). `old` is the file it replaced under another name, or NULL: its
   icon moves with it, keeping its place in the drawer. */
void project_icon_saved(const char *path, const char *old);

/* The project C64-Pad was started with into `out` (PATH_MAX_LEN): its
   icon double-clicked, shift-clicked with C64-Pad's or dropped on it, or
   named in the Shell. 0 when there is none. */
int start_project(int argc, char **argv, char *out);

#endif
