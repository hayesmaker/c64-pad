/*
 * Charsets (the app's src/c64/charset.ts, charset-match.ts and the charset
 * rules of project.ts): reading chars in every mode, and the edits the
 * Character Worksheet and project page make.
 *
 * Edits change the charset in place and keep the app's key order and
 * values, so a saved file matches what the app would write. They return 1
 * when done (or nothing needed changing), 0 when out of memory, and -1 when
 * the app refuses (it would throw).
 *
 * Pixels are edited with bitmap.h on c64_char_data() (CHAR_SHAPE, with
 * c64_char_mc() for the pixel layout), as the app's setCharPixel and the
 * flips, shifts and invert do.
 */
#ifndef C64PAD_CHARSET_H
#define C64PAD_CHARSET_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

#define CHARSET_SIZE 256      /* chars in a text charset */
#define CHAR_BYTES 8
#define MAX_BITMAP_TILES 1024 /* tiles a bitmap charset can hold */
#define ATTRIBUTE_COUNT 16
#define MAX_ATTRIBUTE_NAME 24 /* UTF-16 units, as the app's slice() */

typedef enum CharsetMode { CS_HIRES, CS_MULTICOLOR, CS_ECM, CS_BITMAP } CharsetMode;

/* Where a pen's colour lives (the app's CharSlot). */
typedef enum CharSlot {
  SLOT_BACKGROUND,
  SLOT_MULTICOLOR1,
  SLOT_MULTICOLOR2,
  SLOT_CHAR,
  SLOT_SCREEN1,
  SLOT_SCREEN2,
  SLOT_ECM1,
  SLOT_ECM2,
  SLOT_ECM3
} CharSlot;

/* The PETSCII starters: blank, the upper case / graphics set, or the
   lower / upper case set. */
typedef enum PetsciiSet { PETSCII_NONE, PETSCII_UPPER, PETSCII_LOWER } PetsciiSet;

extern const unsigned char c64_chargen_rom[4096];

/* ---- reading */

CharsetMode c64_charset_mode(const JNode *cs);
const char *c64_charset_mode_name(CharsetMode mode); /* "hires", ... */
/* Chars stored: 256, or 256-1024 in a bitmap charset. */
size_t c64_charset_size(const JNode *cs);
/* Usable chars: 64 in ECM, otherwise all stored. */
size_t c64_char_count(const JNode *cs);
/* Screen codes a map may hold: 256 in ECM, otherwise one per char. */
size_t c64_code_count(const JNode *cs);
/* The char's 8 bytes, or NULL (index past c64_char_count, or damaged). */
uint8_t *c64_char_data(const JNode *cs, size_t i);
/* Multicolour pixels: bitmap mode, or a multicolour-mode char with colour
   bit 3 set. */
int c64_char_mc(const JNode *cs, size_t i);
/* The colour the char is drawn in (in multicolour mode without the flag). */
int c64_char_color(const JNode *cs, size_t i);
/* Bitmap mode: the screen RAM colours of pixel values 01 and 10. */
void c64_char_screen_colors(const JNode *cs, size_t i, int *s1, int *s2);
int c64_char_attribute(const JNode *cs, size_t i);
/* A charset register: background, the multicolours, ECM backgrounds 1-3. */
int c64_charset_register(const JNode *cs, CharSlot slot);
/* The colour behind a pen slot for char i (slotColor). */
int c64_slot_color(const JNode *cs, size_t i, CharSlot slot);
/* C64 colour per pixel value (charPixelColors); returns how many (2 or 4).
   ecm_background 0-3 picks the ECM background. */
int c64_char_pixel_colors(const JNode *cs, size_t i, int ecm_background, int out[4]);
/* The char as 64 C64 colours, 8x8 row-major (renderChar). */
void c64_render_char(const JNode *cs, size_t i, int ecm_background, uint8_t out[64]);
/* The char as it looks with background pixels as -1 (charLook). */
void c64_char_look(const JNode *cs, size_t i, int8_t out[64]);
/* "None", the attribute's name, or its number in hex (attributeLabel), as
   UTF-8. */
void c64_attribute_label(const JNode *cs, int value, char *out, size_t size);

/* ---- one charset */

/* setCharsetMode: keeps pixels; colours are cleaned up as the app does. */
int c64_charset_set_mode(JNode *cs, CharsetMode mode);
/* setSlotColor: a char's colour RAM or screen colours, or a register. */
int c64_set_slot_color(JNode *cs, size_t i, CharSlot slot, int color);
/* setCharMulticolor (multicolour mode only). */
int c64_char_set_mc(JNode *cs, size_t i, int on);
int c64_char_set_attribute(JNode *cs, size_t i, int value);
/* setAttributeName: value 1-15; the name is trimmed and cut to 24. */
int c64_charset_set_attribute_name(JNode *cs, int value, const char *utf8);
/* rotateCharClockwise (hires pixel chars only). */
int c64_char_rotate(JNode *cs, size_t i);
/* copyChar: pixels, colours and attribute of `from` onto `to`. */
int c64_char_copy(JNode *cs, size_t from, size_t to);
/* swapChars: pixels, colours and attributes. Maps are not changed. */
int c64_char_swap(JNode *cs, size_t a, size_t b);
/* The charset panel's Paste: pixels, colour RAM and attribute. */
int c64_char_paste(JNode *cs, size_t i, const uint8_t bytes[8], int color, int attribute);
/* resizeCharset (bitmap charsets only, 256-1024 tiles). */
int c64_charset_resize(JNode *cs, size_t size);
/* "Clear all" (PETSCII_NONE) or "Load PETSCII": every char's pixels,
   keeping colours, attributes and the size. */
int c64_charset_fill(JNode *cs, PetsciiSet set);

/* ---- charsets in a project */

/* Maps using charset cs (by id). */
size_t c64_maps_using_charset(const JNode *project, const JNode *cs);
/* The fewest tiles a bitmap charset can shrink to (trimmedSize). */
size_t c64_charset_trimmed_size(const JNode *project, const JNode *cs);
/* "New charset": createCharset({ name, data }) added last. name NULL picks
   nextName('Charset', ...); otherwise it is trimmed (empty is refused). */
int c64_add_charset(JNode *project, const char *name_utf8, PetsciiSet start);
/* Deleting charset i: unused, or (reassign >= 0) with its maps moved to
   charset `reassign`, their cells matched to the same-looking chars. */
int c64_remove_charset(JNode *project, size_t i, long reassign);
/* switchMapCharset: map m onto charset cs_to, matching chars. */
int c64_switch_map_charset(JNode *project, size_t m, size_t cs_to);

#endif
