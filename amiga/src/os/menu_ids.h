#ifndef C64PAD_MENU_IDS_H
#define C64PAD_MENU_IDS_H

enum {
  M_NEW = 1,
  M_OPEN,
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
  M_THUMBNAILS
};

/* Menu and item numbers, for OnMenu / OffMenu (bars count as items). */
enum { MENU_PROJECT, MENU_EDIT, MENU_SPRITE, MENU_CHARS, MENU_CHARSET, MENU_SETTINGS };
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

enum { ITEM_THUMBNAILS = 3 };

void choose_screen_mode(void);
/* Settings > Show thumbnails, from the menu (from_menu) or the T key. */
void toggle_thumbnails(int from_menu);

#endif
