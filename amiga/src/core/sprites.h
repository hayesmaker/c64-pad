/*
 * Sprite sets, sprites and animations, ported from src/c64/sprite-set.ts,
 * src/c64/sprite.ts and the sprite parts of src/c64/project.ts.
 *
 * These change the project's JSON tree in place, producing exactly the
 * objects (key order included) the TypeScript functions would. Sprites are
 * addressed by index in their set. Functions returning int give 1 when done,
 * 0 when out of memory (nothing changed) and -1 when the app's rules refuse
 * it (nothing changed).
 */
#ifndef C64PAD_SPRITES_H
#define C64PAD_SPRITES_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

#define SPRITE_WIDTH 24 /* hires pixels; renders are always 24x21 */
#define SPRITE_HEIGHT 21

/* ---- reading */

JNode *c64_sprites(const JNode *set); /* the set's "sprites" array */
size_t c64_sprite_count(const JNode *set);
JNode *c64_sprite_at(const JNode *set, size_t i);
/* Index of the sprite with this id (a J_STRING node or NULL), or -1. */
long c64_sprite_index(const JNode *set, const JNode *id);
/* Multicolour pixels (2 bits each): any mode but "hires", as bitmap.ts reads. */
int c64_sprite_mc(const JNode *sprite);
/* The 63 data bytes, or NULL if damaged. */
uint8_t *c64_sprite_data(const JNode *sprite);
long c64_int(const JNode *obj, const char *key, long fallback);
/* JS truthiness of obj[key] (expandX, expandY). */
int c64_flag(const JNode *obj, const char *key);

/* Overlay pairs: the sprite drawn over sprite i, and the sprite that sprite
   i is drawn over (its base). -1 when there is none. */
long c64_overlay_of(const JNode *set, size_t i);
long c64_overlay_base(const JNode *set, size_t i);
/* Whether sprite i can be an animation frame (not an overlay). */
int c64_is_frame_sprite(const JNode *set, size_t i);

/*
 * renderSprite: C64 colour per hires pixel (24x21, row-major), -1 where
 * transparent. Multicolour pixels fill two columns. with_overlay adds the
 * sprite's overlay on top.
 */
void c64_render_sprite(const JNode *set, const JNode *sprite, int with_overlay,
                       int8_t out[SPRITE_WIDTH * SPRITE_HEIGHT]);

/* ---- one sprite */

int c64_sprite_set_mode(JNode *sprite, int mc);
int c64_sprite_set_color(JNode *sprite, int color);
int c64_sprite_toggle(JNode *sprite, const char *key); /* expandX / expandY */
/* Paste pixels: data and mode from another sprite (the app's clipboard). */
int c64_sprite_paste(JNode *sprite, const uint8_t data[63], const JNode *mode);
/* name or notes; utf8 is copied. */
int c64_set_text(JNode *obj, const char *key, const char *utf8);
/* Multicolour 1 (which = 1) or 2 of a set. */
int c64_sprite_set_multicolor(JNode *set, int which, int color);

/* ---- the set's sprites */

/* The strip's Add: a blank "Sprite <n>" in the given mode (copied from the
   selected sprite's "mode" node) at the end. */
int c64_add_sprite(JNode *set, const JNode *mode);
/* Copies sprite i after itself; an overlay pair is copied as a pair. */
int c64_duplicate_sprite(JNode *set, size_t i);
/* Removes sprite i and every reference to it. The app keeps at least one
   sprite: refused for the last one. */
int c64_remove_sprite(JNode *set, size_t i);
int c64_move_sprite(JNode *set, size_t from, size_t to);
/* Draws sprite `overlay` over sprite `base`, or clears with overlay < 0. */
int c64_set_overlay(JNode *set, size_t base, long overlay);
/* A new black hires overlay right after sprite `base`; *made is its index. */
int c64_add_overlay(JNode *set, size_t base, size_t *made);

/* ---- animations */

JNode *c64_animations(const JNode *set);
/* New animation: "Animation <n>" with the first two frame sprites. */
int c64_add_animation(JNode *set);
int c64_animation_set_speed(JNode *set, size_t a, long speed);
/* loop = 1 for "loop", 0 for "pingpong" */
int c64_animation_set_loop(JNode *set, size_t a, int loop);
/* Replaces the frames with sprite indices (frames[i] < sprite count). */
int c64_animation_set_frames(JNode *set, size_t a, const size_t *frames, size_t n);
int c64_remove_animation(JNode *set, size_t a);
/* animationSequence as sprite indices (-1 for a frame whose sprite is gone).
   Writes at most max; returns the full length. */
size_t c64_animation_sequence(const JNode *set, size_t a, long *out, size_t max);

/* ---- sprite sets in a project */

/* "New sprite set": createSpriteSet({ name: nextName('Sprites', ...) }). */
int c64_add_sprite_set(JNode *project);
/* duplicateAsset for project[kind][i] ("spriteSets", "charsets", "maps"). */
int c64_duplicate_asset(JNode *project, const char *kind, size_t i);
int c64_remove_sprite_set(JNode *project, size_t i);

#endif
