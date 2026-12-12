/* Undo and redo per asset (see undo.h). */
#include "undo.h"

#include <stdlib.h>
#include <string.h>

static void copy_id(char *dst, const char *src) {
  strncpy(dst, src ? src : "", UNDO_ID_MAX - 1);
  dst[UNDO_ID_MAX - 1] = 0;
}

/* The asset's slot in project[kind], or NULL. */
static JNode **asset_slot(const JNode *project, const char *kind, const char *asset_id) {
  JNode *list = j_get(project, kind);
  size_t i;
  if (!list || list->type != J_ARRAY) return NULL;
  for (i = 0; i < list->u.arr.n; i++) {
    if (j_is_string(j_get(list->u.arr.items[i], "id"), asset_id)) return &list->u.arr.items[i];
  }
  return NULL;
}

/* The slot holding the part a step is about: the asset, or one sprite of it. */
static JNode **part_slot(const JNode *project, const char *kind, const char *asset_id,
                         const char *sub_id) {
  JNode **asset = asset_slot(project, kind, asset_id), *sprites;
  size_t i;
  if (!asset || !sub_id || !sub_id[0]) return asset;
  sprites = j_get(*asset, "sprites");
  if (!sprites || sprites->type != J_ARRAY) return NULL;
  for (i = 0; i < sprites->u.arr.n; i++) {
    if (j_is_string(j_get(sprites->u.arr.items[i], "id"), sub_id)) return &sprites->u.arr.items[i];
  }
  return NULL;
}

void undo_init(Undo *u, size_t budget, int limit) {
  memset(u, 0, sizeof *u);
  u->budget = budget;
  u->limit = limit > 0 ? limit : UNDO_DEFAULT_LIMIT;
}

static void free_step(Undo *u, UndoStep *s) {
  j_free(s->before);
  j_free(s->after);
  u->bytes -= s->bytes;
  s->before = s->after = NULL;
  s->bytes = 0;
}

/* Removes steps [from, to) of a history. */
static void drop_steps(Undo *u, UndoHistory *h, int from, int to) {
  int i;
  if (from >= to) return;
  for (i = from; i < to; i++) free_step(u, &h->steps[i]);
  memmove(&h->steps[from], &h->steps[to], (size_t)(h->n - to) * sizeof(UndoStep));
  h->n -= to - from;
  if (h->pos > to) h->pos -= to - from;
  else if (h->pos > from) h->pos = from;
}

void undo_cancel(Undo *u) {
  j_free(u->pending.before);
  u->pending.before = NULL;
  u->pending.active = 0;
}

void undo_clear(Undo *u) {
  int i;
  undo_cancel(u);
  for (i = 0; i < u->n_hist; i++) {
    drop_steps(u, &u->hist[i], 0, u->hist[i].n);
    free(u->hist[i].steps);
  }
  free(u->hist);
  u->hist = NULL;
  u->n_hist = 0;
  u->bytes = 0;
}

static UndoHistory *find_hist(const Undo *u, const char *asset_id) {
  int i;
  for (i = 0; i < u->n_hist; i++) {
    if (strcmp(u->hist[i].asset_id, asset_id) == 0) return &u->hist[i];
  }
  return NULL;
}

void undo_forget(Undo *u, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  int i;
  if (!h) return;
  drop_steps(u, h, 0, h->n);
  free(h->steps);
  i = (int)(h - u->hist);
  memmove(h, h + 1, (size_t)(u->n_hist - i - 1) * sizeof(UndoHistory));
  u->n_hist--;
}

static UndoHistory *get_hist(Undo *u, const char *kind, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id), *grown;
  if (h) return h;
  grown = realloc(u->hist, (size_t)(u->n_hist + 1) * sizeof(UndoHistory));
  if (!grown) return NULL;
  u->hist = grown;
  h = &u->hist[u->n_hist++];
  memset(h, 0, sizeof *h);
  strncpy(h->kind, kind, sizeof h->kind - 1);
  copy_id(h->asset_id, asset_id);
  return h;
}

int undo_begin(Undo *u, const JNode *project, const char *kind, const char *asset_id,
               const char *sub_id) {
  JNode **slot = part_slot(project, kind, asset_id, sub_id);
  undo_cancel(u);
  if (!slot) return 0;
  u->pending.before = j_clone(*slot);
  if (!u->pending.before) return 0;
  strncpy(u->pending.kind, kind, sizeof u->pending.kind - 1);
  u->pending.kind[sizeof u->pending.kind - 1] = 0;
  copy_id(u->pending.asset_id, asset_id);
  copy_id(u->pending.sub_id, sub_id);
  u->pending.active = 1;
  return 1;
}

/* The oldest step of any history (that history in *which), or NULL. */
static UndoStep *oldest(Undo *u, UndoHistory **which) {
  UndoStep *best = NULL;
  int i, k;
  for (i = 0; i < u->n_hist; i++) {
    for (k = 0; k < u->hist[i].n; k++) {
      UndoStep *s = &u->hist[i].steps[k];
      if (!best || s->seq < best->seq) {
        best = s;
        *which = &u->hist[i];
      }
    }
  }
  return best;
}

void undo_trim(Undo *u, size_t bytes) {
  size_t target = u->bytes > bytes ? u->bytes - bytes : 0;
  while (u->bytes > target) {
    UndoHistory *h = NULL;
    UndoStep *s = oldest(u, &h);
    int k;
    if (!s) break;
    k = (int)(s - h->steps);
    /* dropping an undo step drops everything older in that history too, and
       a redo step everything newer, so the steps left still chain */
    if (k < h->pos) drop_steps(u, h, 0, k + 1);
    else drop_steps(u, h, k, h->n);
  }
}

int undo_commit(Undo *u, const JNode *project, const char *group) {
  JNode **slot;
  UndoHistory *h;
  UndoStep *top;
  JNode *after;
  if (!u->pending.active) return 0;
  slot = part_slot(project, u->pending.kind, u->pending.asset_id, u->pending.sub_id);
  if (!slot || j_equal(*slot, u->pending.before)) {
    undo_cancel(u);
    return 0;
  }
  h = get_hist(u, u->pending.kind, u->pending.asset_id);
  after = j_clone(*slot);
  if (!h || !after) {
    j_free(after);
    undo_cancel(u);
    return -1;
  }
  top = h->pos > 0 ? &h->steps[h->pos - 1] : NULL;
  if (group && h->group[0] && strcmp(h->group, group) == 0 && top && h->pos == h->n &&
      strcmp(top->sub_id, u->pending.sub_id) == 0) {
    /* the open group: the newest step now ends here */
    u->bytes -= top->bytes;
    j_free(top->after);
    top->after = after;
    top->bytes = j_mem_size(top->before) + j_mem_size(after);
    u->bytes += top->bytes;
    undo_cancel(u);
    return 1;
  }
  drop_steps(u, h, h->pos, h->n); /* a new change ends the redo steps */
  if (h->n == h->cap) {
    int cap = h->cap ? h->cap * 2 : 16;
    UndoStep *grown = realloc(h->steps, (size_t)cap * sizeof(UndoStep));
    if (!grown) {
      j_free(after);
      undo_cancel(u);
      return -1;
    }
    h->steps = grown;
    h->cap = cap;
  }
  top = &h->steps[h->n++];
  memset(top, 0, sizeof *top);
  copy_id(top->sub_id, u->pending.sub_id);
  top->before = u->pending.before;
  top->after = after;
  top->bytes = j_mem_size(top->before) + j_mem_size(after);
  top->seq = ++u->seq;
  u->bytes += top->bytes;
  h->pos = h->n;
  u->pending.before = NULL;
  u->pending.active = 0;
  strncpy(h->group, group ? group : "", sizeof h->group - 1);
  h->group[sizeof h->group - 1] = 0;
  if (h->n > u->limit) drop_steps(u, h, 0, h->n - u->limit);
  if (u->bytes > u->budget) {
    /* keep the step just made, whatever its size */
    size_t keep = top->bytes;
    if (u->budget > keep) undo_trim(u, u->bytes - u->budget);
  }
  return 1;
}

void undo_close_group(Undo *u, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  if (h) h->group[0] = 0;
}

int undo_can_undo(const Undo *u, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  return h && h->pos > 0;
}

int undo_can_redo(const Undo *u, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  return h && h->pos < h->n;
}

/* Puts a copy of `state` in the step's place; drops the history if the
   part is gone (it can no longer be found). */
static int apply(Undo *u, JNode *project, UndoHistory *h, UndoStep *s, const JNode *state) {
  JNode **slot = part_slot(project, h->kind, h->asset_id, s->sub_id);
  JNode *copy;
  if (!slot) {
    undo_forget(u, h->asset_id);
    return 0;
  }
  copy = j_clone(state);
  if (!copy) return 0;
  j_free(*slot);
  *slot = copy;
  h->group[0] = 0;
  return 1;
}

int undo_undo(Undo *u, JNode *project, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  if (!h || h->pos == 0) return 0;
  if (!apply(u, project, h, &h->steps[h->pos - 1], h->steps[h->pos - 1].before)) return 0;
  h->pos--;
  return 1;
}

int undo_redo(Undo *u, JNode *project, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  if (!h || h->pos >= h->n) return 0;
  if (!apply(u, project, h, &h->steps[h->pos], h->steps[h->pos].after)) return 0;
  h->pos++;
  return 1;
}
