#ifndef C64PAD_MENU_IDS_H
#define C64PAD_MENU_IDS_H

enum {
  M_NEW = 1,
  M_OPEN,
  M_SAVE,
  M_SAVE_AS,
  M_CLOSE,
  M_ABOUT,
  M_QUIT,
  M_SCREEN_MODE,
  M_DRAWER,
  /* Edit */
  M_UNDO,
  M_REDO,
  M_COPY,
  M_PASTE,
  /* Sprite */
  M_SP_ADD,
  M_SP_DUP,
  M_SP_OVERLAY,
  M_SP_SEPARATE,
  M_SP_LEFT,
  M_SP_RIGHT,
  M_SP_DELETE,
  M_SET_NEW,
  M_SET_DUP,
  M_SET_DELETE,
  M_SET_RENAME,
  M_SP_OVERLAY_WITH,
  M_SP_NOTES,
  /* Chars */
  M_CH_SWAP,
  M_CH_ATTRIBUTE,
  M_CH_NAME_ATTRIBUTE,
  M_CH_SHOW_ATTRIBUTES,
  /* Charset */
  M_CS_HIRES, /* M_CS_HIRES + CharsetMode */
  M_CS_MULTICOLOR,
  M_CS_ECM,
  M_CS_BITMAP,
  M_CS_ADD_TILES,
  M_CS_TRIM_TILES,
  M_CH_PETSCII_UPPER,
  M_CH_PETSCII_LOWER,
  M_CH_CLEAR_ALL,
  M_CS_NEW,
  M_CS_DUP,
  M_CS_RENAME,
  M_CS_DELETE,
  M_THUMBNAILS,
  M_AUTOSAVE,
  M_ICONS,
  M_DARK,
  /* Map */
  M_MAP_NEW,
  M_MAP_DUP,
  M_MAP_RENAME,
  M_MAP_DELETE,
  M_MAP_SWITCH,
  M_MAP_BLANK,
  M_MAP_GRID,
  M_MAP_ZOOM_IN,
  M_MAP_ZOOM_OUT,
  M_MAP_NEXT,
  M_MAP_SEL_BRUSH,
  M_MAP_SEL_CLEAR,
  M_MAP_SEL_DROP,
  M_MAP_SEL_INSERT,
  M_MAP_RESIZE,
  M_MAP_RULERS,
  M_MAP_NAV,
  M_EXPORT,
  M_IMPORT_CTM,
  M_IMPORT_KOALA,
  /* Trace */
  M_TR_LOAD,
  M_TR_REMOVE,
  M_TR_SHOW,
  M_TR_UNDER,
  M_TR_OP25,
  M_TR_OP50,
  M_TR_OP75,
  M_TR_OP100,
  M_TR_SIZE_ONE, /* + TraceSize */
  M_TR_SIZE_WIDTH,
  M_TR_SIZE_HEIGHT,
  M_TR_SIZE_FIT,
  M_TR_SIZE_STRETCH,
  M_TR_SIZE_CUSTOM,
  M_TR_ANCHOR, /* + anchor 0-8 */
  M_TR_ANCHOR_LAST = M_TR_ANCHOR + 8,
  M_TR_NUDGE,
  M_TR_CROP,
  M_TR_RESET,
  M_TR_NEXT,
  M_TR_PREV,
  M_TR_PIN,
  M_TR_PIN_BRUSH,
  /* Project: the project page's fields, as menu items (low res hides them) */
  M_PROJ_NAME,
  M_PROJ_NOTES,
  M_PALETTE_0 /* + palette index */
};

/* Menu and item numbers, for OnMenu / OffMenu (bars count as items). */
enum {
  ITEM_SAVE = 2,
  ITEM_SAVE_AS = 3,
  ITEM_IMPORT_CTM = 5,
  ITEM_IMPORT_KOALA = 6,
  ITEM_EXPORT = 7,
  ITEM_PROJ_NAME = 9,
  ITEM_PROJ_NOTES = 10,
  ITEM_PALETTE = 11,
  ITEM_CLOSE = 13
};
enum { MENU_PROJECT, MENU_EDIT, MENU_SPRITE, MENU_CHARS, MENU_CHARSET, MENU_MAP, MENU_TRACE, MENU_SETTINGS };
enum {
  ITEM_TR_LOAD = 0,
  ITEM_TR_REMOVE = 1,
  ITEM_TR_SHOW = 3,
  ITEM_TR_UNDER = 4,
  ITEM_TR_OPACITY = 5,
  ITEM_TR_SIZE = 7,
  ITEM_TR_PLACE = 8,
  ITEM_TR_NUDGE = 9,
  ITEM_TR_CROP = 10,
  ITEM_TR_RESET = 11,
  ITEM_TR_NEXT = 13,
  ITEM_TR_PREV = 14,
  ITEM_TR_PIN = 15,
  ITEM_TR_PIN_BRUSH = 16
};
enum {
  ITEM_MAP_NEW = 0,
  ITEM_MAP_DUP = 1,
  ITEM_MAP_RENAME = 2,
  ITEM_MAP_DELETE = 3,
  ITEM_MAP_RESIZE = 5,
  ITEM_MAP_SWITCH = 6,
  ITEM_MAP_BLANK = 7,
  ITEM_MAP_SEL_BRUSH = 9,
  ITEM_MAP_SEL_CLEAR = 10,
  ITEM_MAP_SEL_DROP = 11,
  ITEM_MAP_SEL_INSERT = 12,
  ITEM_MAP_GRID = 14,
  ITEM_MAP_RULERS = 15,
  ITEM_MAP_NAV = 16,
  ITEM_MAP_ZOOM_IN = 17,
  ITEM_MAP_ZOOM_OUT = 18,
  ITEM_MAP_NEXT = 20
};
enum { ITEM_UNDO = 0, ITEM_REDO = 1, ITEM_COPY = 3, ITEM_PASTE = 4 };
enum {
  ITEM_SP_ADD = 0,
  ITEM_SP_DUP = 1,
  ITEM_SP_NOTES = 2,
  ITEM_SP_OVERLAY = 4,
  ITEM_SP_OVERLAY_WITH = 5,
  ITEM_SP_SEPARATE = 6,
  ITEM_SP_LEFT = 8,
  ITEM_SP_RIGHT = 9,
  ITEM_SP_DELETE = 11,
  ITEM_SET_NEW = 13,
  ITEM_SET_DUP = 14,
  ITEM_SET_RENAME = 15,
  ITEM_SET_DELETE = 16
};
enum { ITEM_CH_SWAP = 0, ITEM_CH_ATTRIBUTE = 2, ITEM_CH_NAME_ATTRIBUTE = 3, ITEM_CH_SHOW_ATTRIBUTES = 4 };
enum {
  ITEM_CS_MODE = 0, /* + CharsetMode */
  ITEM_CS_ADD_TILES = 5,
  ITEM_CS_TRIM_TILES = 6,
  ITEM_CS_PETSCII_UPPER = 8,
  ITEM_CS_PETSCII_LOWER = 9,
  ITEM_CS_CLEAR_ALL = 10,
  ITEM_CS_NEW = 12,
  ITEM_CS_DUP = 13,
  ITEM_CS_RENAME = 14,
  ITEM_CS_DELETE = 15
};

enum { ITEM_THUMBNAILS = 3, ITEM_AUTOSAVE = 4, ITEM_ICONS = 5, ITEM_DARK = 6 };
void toggle_dark(void);

void choose_screen_mode(void);
/* Settings > Show thumbnails, from the menu (from_menu) or the T key. */
void toggle_thumbnails(int from_menu);
/* Settings > Autosave, from the menu. */
void toggle_autosave(void);
/* Settings > Save icons, from the menu. */
void toggle_icons(void);

#endif
