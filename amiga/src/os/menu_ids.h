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
  /* Chars */
  M_CH_SWAP,
  M_CH_PETSCII_UPPER,
  M_CH_PETSCII_LOWER,
  M_CH_CLEAR_ALL
};

/* Menu and item numbers, for OnMenu / OffMenu (bars count as items). */
enum { MENU_PROJECT, MENU_EDIT, MENU_SPRITE, MENU_CHARS, MENU_SETTINGS };
enum { ITEM_UNDO = 0, ITEM_REDO = 1, ITEM_COPY = 3, ITEM_PASTE = 4 };
enum {
  ITEM_SP_ADD = 0,
  ITEM_SP_DUP = 1,
  ITEM_SP_OVERLAY = 3,
  ITEM_SP_SEPARATE = 4,
  ITEM_SP_LEFT = 6,
  ITEM_SP_RIGHT = 7,
  ITEM_SP_DELETE = 9,
  ITEM_SET_NEW = 11,
  ITEM_SET_DUP = 12,
  ITEM_SET_DELETE = 13
};

void choose_screen_mode(void);

#endif
