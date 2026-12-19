/*
 * C64-Pad for the New 3DS family: phase 0's two-screen hello.
 *
 * Shows the version and free memory on the top screen, the default C64
 * palette (from the shared core) and a touch readout on the bottom one, and
 * quits to the Homebrew Launcher with Start. Proves the toolchain, the core
 * on ARM, both screens, touch and the 3dslink loop.
 */
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>

#include "core/palette.h"
#include "version.h"

#define TOP_W 400
#define BOTTOM_W 320
#define SCREEN_H 240

static u32 rgb_to_c2d(uint32_t rgb) {
  return C2D_Color32((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 0xff);
}

/* One line of text, parsed into the frame's buffer and drawn. */
static void text(C2D_TextBuf buf, float x, float y, float size, u32 colour, u32 flags,
                 const char *s) {
  C2D_Text t;
  C2D_TextParse(&t, buf, s);
  C2D_TextOptimize(&t);
  C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0.5f, size, size, colour);
}

int main(void) {
  /* The New 3DS's 804 MHz clock and L2 cache. */
  osSetSpeedupEnable(true);

  gfxInitDefault();
  C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
  C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
  C2D_Prepare();

  C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
  C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
  C2D_TextBuf buf = C2D_TextBufNew(1024);

  const C64Palette *pal = &c64_palettes[c64_default_palette];
  const u32 paper = C2D_Color32(0xf4, 0xf1, 0xe8, 0xff);
  const u32 ink = C2D_Color32(0x22, 0x22, 0x22, 0xff);
  const u32 faint = C2D_Color32(0x77, 0x77, 0x77, 0xff);

  bool new3ds = false;
  APT_CheckNew3DS(&new3ds);

  char line[128];
  touchPosition touch = {0};
  bool touching = false;

  while (aptMainLoop()) {
    hidScanInput();
    u32 down = hidKeysDown();
    if (down & KEY_START) break;
    touching = hidKeysHeld() & KEY_TOUCH;
    if (touching) hidTouchRead(&touch);

    C2D_TextBufClear(buf);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    /* Top: name, version, the machine. */
    C2D_TargetClear(top, paper);
    C2D_SceneBegin(top);
    text(buf, TOP_W / 2, 40, 1.2f, ink, C2D_AlignCenter, "C64-Pad");
    snprintf(line, sizeof line, "%s edition, version %s", APP_EDITION, APP_VERSION);
    text(buf, TOP_W / 2, 90, 0.6f, ink, C2D_AlignCenter, line);
    snprintf(line, sizeof line, "%s, %lu KB free for the app", new3ds ? "New 3DS" : "Old 3DS",
             (unsigned long)(osGetMemRegionFree(MEMREGION_APPLICATION) / 1024));
    text(buf, TOP_W / 2, 120, 0.5f, faint, C2D_AlignCenter, line);
    text(buf, TOP_W / 2, 200, 0.5f, faint, C2D_AlignCenter, "Start: back to the Homebrew Launcher");

    /* Bottom: the 16 colours of the core's default palette, and touch. */
    C2D_TargetClear(bottom, paper);
    C2D_SceneBegin(bottom);
    snprintf(line, sizeof line, "Palette: %s", pal->name);
    text(buf, 8, 6, 0.5f, ink, 0, line);
    for (int i = 0; i < 16; i++) {
      float x = 8 + (i % 8) * 38, y = 30 + (i / 8) * 58;
      C2D_DrawRectSolid(x, y, 0.5f, 34, 34, rgb_to_c2d(pal->rgb[i]));
      text(buf, x + 17, y + 36, 0.35f, faint, C2D_AlignCenter, c64_color_names[i]);
    }
    if (touching) {
      snprintf(line, sizeof line, "Touch: %d, %d", touch.px, touch.py);
      C2D_DrawRectSolid(touch.px - 3, touch.py - 3, 0.6f, 7, 7, ink);
    } else {
      snprintf(line, sizeof line, "Touch the screen");
    }
    text(buf, BOTTOM_W / 2, SCREEN_H - 22, 0.5f, ink, C2D_AlignCenter, line);

    C3D_FrameEnd(0);
  }

  C2D_TextBufDelete(buf);
  C2D_Fini();
  C3D_Fini();
  gfxExit();
  return 0;
}
