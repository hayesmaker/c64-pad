/*
 * The splash shown while C64-Pad starts, until the projects list is ready:
 * the name in the C64's own letters over a stripe of its 16 colours, and a
 * progress bar for reading the projects drawer (each project is read to
 * list its name, dates and assets, which takes a while on a 68020/030).
 */
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>

#include "core/charset.h"
#include "os/app.h"
#include "os/ws.h"

#define RP (app.win->RPort)

#define TAGLINE "A Commodore 64 Graphics studio for AGA Amigas"

static int active;
static WORD card_x0, card_x1, bar_x0, bar_x1, bar_y0, bar_y1, text_y, drawn;

int splash_active(void) { return active; }

/* Screen code of an ASCII letter, digit or '-' in the upper-case set. */
static int screen_code(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A' + 1;
  if (c >= 'a' && c <= 'z') return c - 'a' + 1;
  return (unsigned char)c; /* digits, '-' and space are the same */
}

/* s in the C64's character ROM, each pixel pw x ph screen pixels. */
static void big_text(WORD x, WORD y, const char *s, WORD pw, WORD ph, ULONG pen) {
  SetAPen(RP, pen);
  for (; *s; s++, x = (WORD)(x + 8 * pw)) {
    const unsigned char *g = c64_chargen_rom + screen_code(*s) * 8;
    int row, col;
    for (row = 0; row < 8; row++) {
      col = 0;
      while (col < 8) {
        int end;
        if (!(g[row] & (0x80 >> col))) {
          col++;
          continue;
        }
        end = col + 1;
        while (end < 8 && (g[row] & (0x80 >> end))) end++;
        RectFill(RP, (WORD)(x + col * pw), (WORD)(y + row * ph), (WORD)(x + end * pw - 1),
                 (WORD)(y + (row + 1) * ph - 1));
        col = end;
      }
    }
  }
}

static void centred(WORD y, ULONG pen, const char *s) {
  WORD w = text_width(s), room = (WORD)(card_x1 - card_x0 - 16);
  if (w > room) w = room;
  draw_text_fit((WORD)((card_x0 + card_x1 - w) / 2), y, room, pen, s);
}

void splash_begin(void) {
  static const char title[] = "C64-PAD";
  WORD w = app.win->Width, h = app.win->Height, lh = line_height();
  WORD ph = (WORD)(app.tall ? 4 : 2), pw, tw, cw, ch, y0, y, k, band;
  char t[64];
  /* square pixels, as big as fits */
  for (;;) {
    pw = ws_wide(ph) > 0 ? ws_wide(ph) : 1;
    tw = (WORD)(7 * 8 * pw);
    if (tw + 48 <= w - 16 || ph == 1) break;
    ph--;
  }
  cw = (WORD)(tw + 64);
  if (cw < text_width("Reading Rainbow-Islands-CE (10 of 10)") + 32)
    cw = (WORD)(text_width("Reading Rainbow-Islands-CE (10 of 10)") + 32);
  if (cw < text_width(TAGLINE) + 32) cw = (WORD)(text_width(TAGLINE) + 32);
  if (cw > w - 16) cw = (WORD)(w - 16);
  band = (WORD)(3 * ph);
  ch = (WORD)(16 + 8 * ph + 8 + band + 10 + 2 * lh + 10 + lh + 6 + lh + 12);
  card_x0 = (WORD)((w - cw) / 2);
  card_x1 = (WORD)(card_x0 + cw - 1);
  y0 = (WORD)((h - ch) / 2);
  if (y0 < 2) y0 = 2;

  draw_fill(0, 0, (WORD)(w - 1), (WORD)(h - 1), PEN_DESK);
  draw_fill((WORD)(card_x0 + 3), (WORD)(y0 + 3), (WORD)(card_x1 + 3), (WORD)(y0 + ch + 2), PEN_RULE_SOFT);
  draw_fill(card_x0, y0, card_x1, (WORD)(y0 + ch - 1), PEN_PAPER);
  draw_frame(card_x0, y0, card_x1, (WORD)(y0 + ch - 1), PEN_RULE);

  /* the name, with a drop shadow, then the 16 colours under it */
  y = (WORD)(y0 + 16);
  big_text((WORD)((card_x0 + card_x1 - tw) / 2 + pw), (WORD)(y + ph), title, pw, ph, PEN_RULE_SOFT);
  big_text((WORD)((card_x0 + card_x1 - tw) / 2), y, title, pw, ph, PEN_TEXT);
  y = (WORD)(y + 8 * ph + 8);
  for (k = 0; k < 16; k++) {
    WORD sx0 = (WORD)(card_x0 + 1 + (LONG)(cw - 2) * k / 16);
    WORD sx1 = (WORD)(card_x0 + (LONG)(cw - 2) * (k + 1) / 16);
    draw_fill(sx0, y, sx1, (WORD)(y + band - 1), (ULONG)PEN_C64(k));
  }
  y = (WORD)(y + band + 10);
  centred(y, PEN_TEXT, TAGLINE);
  snprintf(t, sizeof t, "%s \267 version %s", APP_EDITION, APP_VERSION);
  centred((WORD)(y + lh), PEN_MUTED, t);

  /* the progress bar and what is being read */
  bar_y0 = (WORD)(y + 2 * lh + 10);
  bar_y1 = (WORD)(bar_y0 + lh);
  bar_x0 = (WORD)(card_x0 + 24);
  bar_x1 = (WORD)(card_x1 - 24);
  draw_frame(bar_x0, bar_y0, bar_x1, bar_y1, PEN_RULE);
  text_y = (WORD)(bar_y1 + 6);
  drawn = 0;
  active = 1;
  splash_status("Starting...");
}

void splash_status(const char *latin1) {
  if (!active) return;
  draw_fill((WORD)(card_x0 + 1), text_y, (WORD)(card_x1 - 1), (WORD)(text_y + line_height() - 1), PEN_PAPER);
  centred(text_y, PEN_MUTED, latin1);
}

/* permille of the whole job; the bar only grows (solid, as the app's
   load bar in the status line) */
void splash_progress(ULONG permille) {
  WORD inner = (WORD)(bar_x1 - bar_x0 - 3), w;
  if (!active) return;
  if (permille > 1000) permille = 1000;
  w = (WORD)((ULONG)inner * permille / 1000);
  if (w <= drawn) return;
  draw_fill((WORD)(bar_x0 + 2 + drawn), (WORD)(bar_y0 + 2), (WORD)(bar_x0 + 1 + w), (WORD)(bar_y1 - 2),
            PEN_PRIMARY);
  drawn = w;
}

/* For now (while the design is settled): stay up until a click or a key,
   so it can be looked at even when the drawer reads quickly. */
void splash_wait(void) {
  int done = 0;
  if (!active) return;
  splash_progress(1000);
  splash_status("Click or press any key");
  while (!done) {
    struct IntuiMessage *msg;
    WaitPort(app.win->UserPort);
    while ((msg = GT_GetIMsg(app.win->UserPort)) != NULL) {
      ULONG cls = msg->Class;
      UWORD code = msg->Code;
      GT_ReplyIMsg(msg);
      if ((cls == IDCMP_MOUSEBUTTONS && code == SELECTUP) || cls == IDCMP_VANILLAKEY ||
          (cls == IDCMP_RAWKEY && !(code & IECODE_UP_PREFIX) && code < 0x60)) {
        done = 1;
      }
    }
  }
}

void splash_end(void) { active = 0; }
