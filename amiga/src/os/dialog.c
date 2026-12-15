/*
 * Small modal dialogs on the app's screen, with GadTools gadgets: a line of
 * text to type (rename, name an attribute) and a list to pick from (which
 * charset maps move to, a starter set). The main window waits with a busy
 * pointer; clicks and keys sent to it meanwhile are dropped.
 */
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <string.h>

#include "os/app.h"
#include "os/dialog.h"

enum { GID_TEXT = 1, GID_LIST, GID_OK, GID_CANCEL };

struct Window *dialog_window(const char *title, WORD w, WORD h, struct Gadget *glist, WORD left, WORD top) {
  struct Screen *s = app.scr;
  WORD bw = (WORD)(s->WBorLeft + s->WBorRight), bh = (WORD)(s->WBorTop + s->Font->ta_YSize + 1 + s->WBorBottom);
  WORD ww = (WORD)(w + bw), wh = (WORD)(h + bh);
  struct Window *win;
  if (left < 0 || left + ww > s->Width) left = (WORD)((s->Width - ww) / 2);
  if (top < 0 || top + wh > s->Height) top = (WORD)((s->Height - wh) / 2);
  if (left < 0) left = 0;
  if (top < 0) top = 0;
  win = OpenWindowTags(
      NULL, WA_CustomScreen, (ULONG)s, WA_Left, left, WA_Top, top,
      WA_Width, ww, WA_Height, wh, WA_Title, (ULONG)title, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
      WA_Activate, TRUE, WA_SmartRefresh, TRUE, WA_NewLookMenus, TRUE, WA_Gadgets, (ULONG)glist,
      WA_IDCMP,
      IDCMP_GADGETUP | IDCMP_GADGETDOWN | IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW | IDCMP_ACTIVEWINDOW | LISTVIEWIDCMP |
          STRINGIDCMP | BUTTONIDCMP,
      TAG_END);
  if (win) GT_RefreshWindow(win, NULL);
  return win;
}

/* A dialog window centred on the screen, inner size w x h. */
static struct Window *open_dialog(const char *title, WORD w, WORD h, struct Gadget *glist) {
  return dialog_window(title, w, h, glist, -1, -1);
}

void dialog_busy(int on) {
  if (app.win) {
    SetWindowPointer(app.win, WA_BusyPointer, on ? TRUE : FALSE, WA_PointerDelay, TRUE, TAG_END);
  }
}

/* Drops input the main window got while a dialog was open. */
void dialog_drop_input(void) {
  struct IntuiMessage *m, *next;
  struct MsgPort *port;
  if (!app.win) return;
  port = app.win->UserPort;
  Forbid();
  for (m = (struct IntuiMessage *)port->mp_MsgList.lh_Head;
       (next = (struct IntuiMessage *)m->ExecMessage.mn_Node.ln_Succ) != NULL; m = next) {
    if (m->Class & (IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_VANILLAKEY | IDCMP_MENUPICK |
                    IDCMP_GADGETUP)) {
      Remove(&m->ExecMessage.mn_Node);
      ReplyMsg(&m->ExecMessage);
    }
  }
  Permit();
}

/* OK and Cancel along the bottom of a dialog, inner width w. */
static struct Gadget *ok_cancel(struct Gadget *g, WORD left, WORD top, WORD w, WORD bh,
                                const char *ok) {
  struct NewGadget ng;
  WORD bw = (WORD)(TextLength(&app.scr->RastPort, (STRPTR)ok, strlen(ok)) + 24);
  if (bw < 80) bw = 80;
  memset(&ng, 0, sizeof ng);
  ng.ng_TextAttr = app.scr->Font;
  ng.ng_VisualInfo = app.vi;
  ng.ng_TopEdge = top;
  ng.ng_Height = bh;
  ng.ng_LeftEdge = left;
  ng.ng_Width = bw;
  ng.ng_GadgetText = (STRPTR)ok;
  ng.ng_GadgetID = GID_OK;
  g = CreateGadget(BUTTON_KIND, g, &ng, TAG_END);
  ng.ng_LeftEdge = (WORD)(left + w - 80);
  ng.ng_Width = 80;
  ng.ng_GadgetText = (STRPTR) "Cancel";
  ng.ng_GadgetID = GID_CANCEL;
  return CreateGadget(BUTTON_KIND, g, &ng, TAG_END);
}

int prompt_text(const char *title, const char *label, char *buf, size_t size, int allow_empty) {
  struct Screen *s = app.scr;
  struct Gadget *glist = NULL, *g, *text_g;
  struct NewGadget ng;
  struct Window *win;
  WORD fh = s->Font->ta_YSize, left = s->WBorLeft + 10, top, w = 300, bh = (WORD)(fh + 6);
  int result = -1;
  if (!app.vi || !s) return 0;
  top = (WORD)(s->WBorTop + fh + 1 + 8);
  g = CreateContext(&glist);
  memset(&ng, 0, sizeof ng);
  ng.ng_TextAttr = s->Font;
  ng.ng_VisualInfo = app.vi;
  ng.ng_LeftEdge = left;
  ng.ng_TopEdge = (WORD)(top + fh + 4);
  ng.ng_Width = w;
  ng.ng_Height = bh;
  ng.ng_GadgetText = (STRPTR)label;
  ng.ng_Flags = PLACETEXT_ABOVE | NG_HIGHLABEL;
  ng.ng_GadgetID = GID_TEXT;
  text_g = g = CreateGadget(STRING_KIND, g, &ng, GTST_String, (ULONG)buf, GTST_MaxChars,
                            (ULONG)(size - 1), TAG_END);
  g = ok_cancel(g, left, (WORD)(ng.ng_TopEdge + bh + 10), w, bh, "OK");
  if (!g) {
    FreeGadgets(glist);
    return 0;
  }
  dialog_busy(1);
  win = open_dialog(title, (WORD)(w + 20), (WORD)(fh * 2 + bh * 2 + 30), glist);
  if (win) {
    ActivateGadget(text_g, win, NULL);
    while (result < 0) {
      struct IntuiMessage *m;
      WaitPort(win->UserPort);
      while (result < 0 && (m = GT_GetIMsg(win->UserPort)) != NULL) {
        ULONG cls = m->Class;
        UWORD code = m->Code;
        struct Gadget *hit = (struct Gadget *)m->IAddress;
        GT_ReplyIMsg(m);
        if (cls == IDCMP_REFRESHWINDOW) {
          GT_BeginRefresh(win);
          GT_EndRefresh(win, TRUE);
        } else if (cls == IDCMP_ACTIVEWINDOW) {
          ActivateGadget(text_g, win, NULL);
        } else if (cls == IDCMP_VANILLAKEY && code == 27) {
          result = 0;
        } else if (cls == IDCMP_GADGETUP) {
          const char *now = (const char *)((struct StringInfo *)text_g->SpecialInfo)->Buffer;
          size_t len;
          /* spaces at either end go, as the app's prompt trims */
          while (*now == ' ') now++;
          len = strlen(now);
          while (len && now[len - 1] == ' ') len--;
          if (hit->GadgetID == GID_CANCEL) {
            result = 0;
          } else if (hit->GadgetID == GID_OK || (hit->GadgetID == GID_TEXT && code != 9)) {
            if (len || allow_empty) {
              if (len > size - 1) len = size - 1;
              memmove(buf, now, len);
              buf[len] = 0;
              result = 1;
            } else {
              DisplayBeep(s);
              ActivateGadget(text_g, win, NULL);
            }
          }
        }
      }
    }
    CloseWindow(win);
  } else {
    result = 0;
  }
  FreeGadgets(glist);
  dialog_drop_input();
  dialog_busy(0);
  return result;
}

int choose_item(const char *title, const char *label, const char *const *items, int n,
                int initial, const char *ok) {
  struct Screen *s = app.scr;
  struct Gadget *glist = NULL, *g;
  struct NewGadget ng;
  struct Window *win;
  struct List list;
  struct Node *nodes;
  WORD fh = s->Font->ta_YSize, left = s->WBorLeft + 10, top, w = 300, bh = (WORD)(fh + 6);
  WORD rows = (WORD)(n < 4 ? 4 : n > 10 ? 10 : n), lv_h = (WORD)(rows * fh + 4);
  int i, sel = initial >= 0 && initial < n ? initial : 0, result = -2;
  ULONG last_secs = 0, last_micros = 0;
  if (!app.vi || !s || n <= 0) return -1;
  nodes = (struct Node *)AllocVec(sizeof(struct Node) * (ULONG)n, MEMF_CLEAR);
  if (!nodes) return -1;
  list.lh_Head = (struct Node *)&list.lh_Tail;
  list.lh_Tail = NULL;
  list.lh_TailPred = (struct Node *)&list.lh_Head;
  for (i = 0; i < n; i++) {
    nodes[i].ln_Name = (char *)items[i];
    AddTail(&list, &nodes[i]);
  }
  top = (WORD)(s->WBorTop + fh + 1 + 8);
  g = CreateContext(&glist);
  memset(&ng, 0, sizeof ng);
  ng.ng_TextAttr = s->Font;
  ng.ng_VisualInfo = app.vi;
  ng.ng_LeftEdge = left;
  ng.ng_TopEdge = (WORD)(top + (label ? fh + 4 : 0));
  ng.ng_Width = w;
  ng.ng_Height = lv_h;
  ng.ng_GadgetText = (STRPTR)label;
  ng.ng_Flags = PLACETEXT_ABOVE | NG_HIGHLABEL;
  ng.ng_GadgetID = GID_LIST;
  g = CreateGadget(LISTVIEW_KIND, g, &ng, GTLV_Labels, (ULONG)&list, GTLV_ShowSelected, 0,
                   GTLV_Selected, (ULONG)sel, GTLV_MakeVisible, (ULONG)sel, TAG_END);
  g = ok_cancel(g, left, (WORD)(ng.ng_TopEdge + lv_h + 10), w, bh, ok);
  if (!g) {
    FreeGadgets(glist);
    FreeVec(nodes);
    return -1;
  }
  dialog_busy(1);
  win = open_dialog(title, (WORD)(w + 20), (WORD)((label ? fh + 4 : 0) + lv_h + bh + 26), glist);
  if (win) {
    while (result == -2) {
      struct IntuiMessage *m;
      WaitPort(win->UserPort);
      while (result == -2 && (m = GT_GetIMsg(win->UserPort)) != NULL) {
        ULONG cls = m->Class, secs = m->Seconds, micros = m->Micros;
        UWORD code = m->Code;
        struct Gadget *hit = (struct Gadget *)m->IAddress;
        GT_ReplyIMsg(m);
        if (cls == IDCMP_REFRESHWINDOW) {
          GT_BeginRefresh(win);
          GT_EndRefresh(win, TRUE);
        } else if (cls == IDCMP_VANILLAKEY) {
          if (code == 27) result = -1;
          else if (code == 13) result = sel;
        } else if (cls == IDCMP_GADGETUP) {
          if (hit->GadgetID == GID_CANCEL) {
            result = -1;
          } else if (hit->GadgetID == GID_OK) {
            result = sel;
          } else if (hit->GadgetID == GID_LIST) {
            /* a second click on the same row picks it */
            if ((int)code == sel && DoubleClick(last_secs, last_micros, secs, micros)) result = sel;
            sel = (int)code;
            last_secs = secs;
            last_micros = micros;
          }
        }
      }
    }
    CloseWindow(win);
  } else {
    result = -1;
  }
  FreeGadgets(glist);
  FreeVec(nodes);
  dialog_drop_input();
  dialog_busy(0);
  return result;
}
