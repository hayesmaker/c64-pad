/*
 * Undo and redo for the worksheets, per asset (as the app's
 * editor/asset-history.ts keeps one history per sprite set, charset or map
 * for the session).
 *
 * A step holds copies of the part of the project that changed, before and
 * after: one sprite for a pen stroke, the whole asset for anything that
 * changes its structure. A whole-asset step keeps only the asset's fields
 * that changed, and of a byte or word table (a charset's pixels, a map's
 * cells) only the changed run, so a pen stroke in an 8 KB charset costs a few
 * bytes. Steps are found again by id, so they survive other edits around
 * them. Steps recorded with the same group while that group is
 * open replace the newest step's "after" instead of adding a step, so a whole
 * pen stroke or a burst of typing undoes in one go (src/c64/history.ts).
 *
 * Each asset keeps at most `limit` steps; when all steps together pass the
 * memory budget, the oldest steps of any asset go first.
 */
#ifndef C64PAD_UNDO_H
#define C64PAD_UNDO_H

#include <stddef.h>

#include "json.h"

#define UNDO_DEFAULT_LIMIT 100 /* DEFAULT_HISTORY_LIMIT */
#define UNDO_ID_MAX 64

/* One changed field of an asset: its whole value, or (range) the bytes
   [off, off + n) of a byte table, before and after. */
typedef struct UndoPatch {
  char *key;
  int range;
  size_t off;
  JNode *before, *after;
} UndoPatch;

typedef struct UndoStep {
  char sub_id[UNDO_ID_MAX]; /* a sprite's id, or "" for the whole asset */
  JNode *before, *after;    /* the whole part, when not patched */
  int patched;              /* the changes are in patches[] instead */
  UndoPatch *patches;
  int n_patches;
  size_t bytes;
  unsigned long seq; /* age, for trimming the oldest first */
} UndoStep;

typedef struct UndoHistory {
  char kind[12]; /* "spriteSets", "charsets" or "maps" */
  char asset_id[UNDO_ID_MAX];
  UndoStep *steps;
  int n, cap;
  int pos; /* steps[0..pos) can be undone, steps[pos..n) redone */
  char group[48]; /* the open group, "" when none */
} UndoHistory;

typedef struct Undo {
  UndoHistory *hist;
  int n_hist;
  size_t bytes, budget;
  int limit;
  unsigned long seq;
  /* the change being recorded (between undo_begin and undo_commit) */
  struct {
    int active;
    char kind[12], asset_id[UNDO_ID_MAX], sub_id[UNDO_ID_MAX];
    JNode *before;
  } pending;
} Undo;

void undo_init(Undo *u, size_t budget, int limit);
/* Forgets everything (closing a project). */
void undo_clear(Undo *u);
/* Forgets one asset's steps (it was deleted or changed elsewhere). */
void undo_forget(Undo *u, const char *asset_id);

/*
 * Recording a change: undo_begin() copies the part about to change, the
 * caller changes the project, then undo_commit() keeps a step if anything
 * changed. sub_id is a sprite id within the asset, or NULL for the whole
 * asset. Returns 0 when out of memory (the change may still go ahead, but
 * cannot be undone; the caller may warn).
 */
int undo_begin(Undo *u, const JNode *project, const char *kind, const char *asset_id,
               const char *sub_id);
/* group: NULL, or a name shared by changes that undo as one step.
   Returns 1 when the change was recorded, 0 when nothing changed, and -1
   when it changed but there was no memory to record it. */
int undo_commit(Undo *u, const JNode *project, const char *group);
void undo_cancel(Undo *u);
/* Ends the asset's open group: the next change makes a new step. */
void undo_close_group(Undo *u, const char *asset_id);

int undo_can_undo(const Undo *u, const char *asset_id);
int undo_can_redo(const Undo *u, const char *asset_id);
/* The number of the step Undo (redo 0) or Redo (redo 1) would take next, 0
   when none. Each step committed gets a new one, so a page can note what a
   step did outside the project (tracing paper following a resize). */
unsigned long undo_step_seq(const Undo *u, const char *asset_id, int redo);
/* Returns 1 when done, 0 when there was nothing to do or no memory. */
int undo_undo(Undo *u, JNode *project, const char *asset_id);
int undo_redo(Undo *u, JNode *project, const char *asset_id);

/* Drops the oldest steps until about `bytes` are free (low memory). */
void undo_trim(Undo *u, size_t bytes);

#endif
