/* The CD32 pad or a joystick as a drawing cursor (see pad.h). */
#include "os/pad.h"

#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/timer.h>
#include <exec/io.h>
#include <intuition/intuitionbase.h>
#include <libraries/lowlevel.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/lowlevel.h>
#include <string.h>

#include "os/app.h"
#include "os/menu_ids.h"

#define PAD_PORT 1          /* the joystick port, port 2 on the case */
#define TICK_MICROS 20000UL /* 50 a second */
#define REPEAT_AFTER 15     /* ticks before a held direction repeats */
#define REPEAT_EVERY 4
#define FAST_AFTER 40       /* off the grids, bigger steps after this */
#define FREE_STEP 4
#define FAST_STEP 16

struct Library *LowLevelBase;

static struct MsgPort *tport, *iport;
static struct timerequest *treq;
static struct IOStdReq *ireq;
static int timer_open, input_open, timer_busy;
static ULONG last;   /* the pad's state at the last tick */
static int held;     /* ticks the direction has been held */

static void timer_start(void) {
  treq->tr_node.io_Command = TR_ADDREQUEST;
  treq->tr_time.tv_secs = 0;
  treq->tr_time.tv_micro = TICK_MICROS;
  SendIO((struct IORequest *)treq);
  timer_busy = 1;
}

int pad_open(void) {
  LowLevelBase = OpenLibrary((STRPTR) "lowlevel.library", 40);
  if (!LowLevelBase) return 0;
  tport = CreateMsgPort();
  iport = CreateMsgPort();
  if (tport) treq = (struct timerequest *)CreateIORequest(tport, sizeof *treq);
  if (iport) ireq = (struct IOStdReq *)CreateIORequest(iport, sizeof *ireq);
  if (treq) timer_open = OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)treq, 0) == 0;
  if (ireq) input_open = OpenDevice((STRPTR) "input.device", 0, (struct IORequest *)ireq, 0) == 0;
  if (!timer_open || !input_open) {
    pad_close();
    return 0;
  }
  last = 0;
  timer_start();
  return 1;
}

void pad_close(void) {
  if (timer_busy) {
    AbortIO((struct IORequest *)treq);
    WaitIO((struct IORequest *)treq);
    timer_busy = 0;
  }
  if (timer_open) CloseDevice((struct IORequest *)treq);
  if (input_open) CloseDevice((struct IORequest *)ireq);
  timer_open = input_open = 0;
  if (treq) DeleteIORequest((struct IORequest *)treq);
  if (ireq) DeleteIORequest((struct IORequest *)ireq);
  treq = NULL;
  ireq = NULL;
  if (tport) DeleteMsgPort(tport);
  if (iport) DeleteMsgPort(iport);
  tport = iport = NULL;
  if (LowLevelBase) CloseLibrary(LowLevelBase);
  LowLevelBase = NULL;
}

ULONG pad_signal(void) { return tport ? 1UL << tport->mp_SigBit : 0; }

/* ---- what goes in through input.device */

static UWORD button_quals(ULONG s) {
  UWORD q = 0;
  if (s & JPF_BUTTON_RED) q |= IEQUALIFIER_LEFTBUTTON;
  if (s & JPF_BUTTON_BLUE) q |= IEQUALIFIER_RBUTTON;
  return q;
}

static void inject(struct InputEvent *ie) {
  ireq->io_Command = IND_WRITEEVENT;
  ireq->io_Data = ie;
  ireq->io_Length = sizeof *ie;
  DoIO((struct IORequest *)ireq);
}

/* The pointer to (x, y) in the window. */
static void move_to(WORD x, WORD y, ULONG s) {
  struct InputEvent ie;
  struct IEPointerPixel pp;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= app.win->Width) x = (WORD)(app.win->Width - 1);
  if (y >= app.win->Height) y = (WORD)(app.win->Height - 1);
  memset(&ie, 0, sizeof ie);
  pp.iepp_Screen = app.scr;
  pp.iepp_Position.X = (WORD)(x + app.win->LeftEdge);
  pp.iepp_Position.Y = (WORD)(y + app.win->TopEdge);
  ie.ie_Class = IECLASS_NEWPOINTERPOS;
  ie.ie_SubClass = IESUBCLASS_PIXEL;
  ie.ie_EventAddress = &pp;
  ie.ie_Qualifier = button_quals(s);
  inject(&ie);
}

static void button(UWORD code, int down, ULONG s) {
  struct InputEvent ie;
  memset(&ie, 0, sizeof ie);
  ie.ie_Class = IECLASS_RAWMOUSE;
  ie.ie_Code = (UWORD)(code | (down ? 0 : IECODE_UP_PREFIX));
  ie.ie_Qualifier = (UWORD)(IEQUALIFIER_RELATIVEMOUSE | button_quals(s));
  inject(&ie);
}

/* ---- the pages */

static int page_grid(PadGrid *g) {
  int r = 0;
  if (app.page == PAGE_SPRITES) r = sprite_page_pad_grid(g);
  else if (app.page == PAGE_CHARS) r = char_page_pad_grid(g);
  else if (app.page == PAGE_MAP) r = map_page_pad_grid(g);
  return r && g->cols > 0 && g->rows > 0 && g->sx > 0 && g->sy > 0;
}

static int in_grid(const PadGrid *g, WORD x, WORD y) {
  return x >= g->x0 && y >= g->y0 && x < g->x0 + g->cols * g->sx && y < g->y0 + g->rows * g->sy;
}

static void page_menu(int id) {
  if (app.page == PAGE_SPRITES) sprite_page_menu(id);
  else if (app.page == PAGE_CHARS) char_page_menu(id);
  else if (app.page == PAGE_MAP) map_page_menu(id);
}

static void page_pen(int dir) {
  if (app.page == PAGE_SPRITES) sprite_page_pad_pen(dir);
  else if (app.page == PAGE_CHARS) char_page_pad_pen(dir);
  else if (app.page == PAGE_MAP) map_page_pad_pen(dir);
}

/* One step of the d-pad: a cell on a grid, else a few pixels (snapping to
   a cell on arriving at a grid). While a button is down the pointer stays
   on the grid; on the map it scrolls the map at the view's edge. */
static void step(int dx, int dy, ULONG s) {
  WORD x = app.win->MouseX, y = app.win->MouseY;
  PadGrid g;
  int drawing = (s & (JPF_BUTTON_RED | JPF_BUTTON_BLUE)) != 0, d;
  if (page_grid(&g) && in_grid(&g, x, y)) {
    int cx = (x - g.x0) / g.sx + dx, cy = (y - g.y0) / g.sy + dy;
    if (cx >= 0 && cy >= 0 && cx < g.cols && cy < g.rows) {
      move_to((WORD)(g.x0 + cx * g.sx + g.sx / 2), (WORD)(g.y0 + cy * g.sy + g.sy / 2), s);
      return;
    }
    if (app.page == PAGE_MAP && map_page_pad_scroll(dx, dy)) {
      /* the map moved under the pointer: a stroke goes on to the new cell */
      page_move(x, y);
      return;
    }
    if (drawing) return;
  }
  d = held >= FAST_AFTER ? FAST_STEP : FREE_STEP;
  x = (WORD)(x + dx * d);
  y = (WORD)(y + dy * d);
  if (page_grid(&g) && in_grid(&g, x, y)) {
    x = (WORD)(g.x0 + (x - g.x0) / g.sx * g.sx + g.sx / 2);
    y = (WORD)(g.y0 + (y - g.y0) / g.sy * g.sy + g.sy / 2);
  }
  move_to(x, y, s);
}

void pad_tick(void) {
  ULONG s, pressed, released;
  int dx, dy;
  if (!tport || !GetMsg(tport)) return;
  timer_busy = 0;
  s = ReadJoyPort(PAD_PORT);
  /* a CD32 pad or a joystick (fire = red, a second button = blue) */
  if ((s & JP_TYPE_MASK) != JP_TYPE_GAMECTLR && (s & JP_TYPE_MASK) != JP_TYPE_JOYSTK) s = 0;
  /* only while C64-Pad's window has the input */
  if (!app.win || IntuitionBase->ActiveWindow != app.win) s = 0;
  pressed = s & ~last;
  released = last & ~s;
  if (app.win && (pressed | released)) {
    if (pressed & JPF_BUTTON_RED) button(IECODE_LBUTTON, 1, s);
    if (released & JPF_BUTTON_RED) button(IECODE_LBUTTON, 0, s);
    if (pressed & JPF_BUTTON_BLUE) button(IECODE_RBUTTON, 1, s);
    if (released & JPF_BUTTON_BLUE) button(IECODE_RBUTTON, 0, s);
    if (pressed & JPF_BUTTON_REVERSE) page_pen(-1);
    if (pressed & JPF_BUTTON_FORWARD) page_pen(1);
    if (pressed & JPF_BUTTON_GREEN) page_menu(M_UNDO);
    if (pressed & JPF_BUTTON_YELLOW) page_menu(M_REDO);
  }
  dx = (s & JPF_JOY_LEFT) ? -1 : (s & JPF_JOY_RIGHT) ? 1 : 0;
  dy = (s & JPF_JOY_UP) ? -1 : (s & JPF_JOY_DOWN) ? 1 : 0;
  if (dx || dy) {
    int moved = (s & (JPF_JOY_LEFT | JPF_JOY_RIGHT | JPF_JOY_UP | JPF_JOY_DOWN)) !=
                (last & (JPF_JOY_LEFT | JPF_JOY_RIGHT | JPF_JOY_UP | JPF_JOY_DOWN));
    if (moved) held = 0;
    else held++;
    if (app.win && (held == 0 || (held >= REPEAT_AFTER && (held - REPEAT_AFTER) % REPEAT_EVERY == 0))) step(dx, dy, s);
  } else {
    held = 0;
  }
  last = s;
  timer_start();
}
