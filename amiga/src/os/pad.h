/*
 * A CD32 pad or a joystick in port 2 as a drawing cursor: the d-pad moves
 * the mouse pointer a grid cell at a time (freely off the grids), red is the
 * left button (paint), blue the right (erase), the shoulders change pen,
 * green and yellow are Undo and Redo (a joystick: fire paints, a second
 * button erases). The pointer and buttons go in through
 * input.device, so everything that answers the mouse answers the pad.
 */
#ifndef C64PAD_OS_PAD_H
#define C64PAD_OS_PAD_H

#include <exec/types.h>

/* Opens lowlevel.library and starts polling (0 when it isn't there). */
int pad_open(void);
void pad_close(void);
/* The signal to Wait for (0 when closed), and what to do on it. */
ULONG pad_signal(void);
void pad_tick(void);

/* A page's grid for the pad: the first cell's corner, the step from cell
   to cell, and how many across and down. */
typedef struct PadGrid {
  WORD x0, y0, sx, sy;
  int cols, rows;
} PadGrid;

#endif
