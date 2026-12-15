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

/* ---- patches: the changed fields of a whole-asset step */

static void free_patches(UndoPatch *p, int n) {
  int i;
  for (i = 0; i < n; i++) {
    free(p[i].key);
    j_free(p[i].before);
    j_free(p[i].after);
  }
  free(p);
}

static size_t step_size(const UndoStep *s) {
  size_t n = 0;
  int i;
  if (!s->patched) return j_mem_size(s->before) + j_mem_size(s->after);
  for (i = 0; i < s->n_patches; i++) {
    n += sizeof(UndoPatch) + strlen(s->patches[i].key) + 1 + j_mem_size(s->patches[i].before) +
         j_mem_size(s->patches[i].after);
  }
  return n;
}

/* Objects with the same keys in the same order: a step can be patches. */
static int same_shape(const JNode *a, const JNode *b) {
  size_t i;
  if (!a || !b || a->type != J_OBJECT || b->type != J_OBJECT || a->u.obj.n != b->u.obj.n) return 0;
  for (i = 0; i < a->u.obj.n; i++) {
    const JStr *ka = &a->u.obj.keys[i], *kb = &b->u.obj.keys[i];
    if (ka->len != kb->len || memcmp(ka->s, kb->s, ka->len) != 0) return 0;
    if (strlen(ka->s) != ka->len) return 0; /* a key with a NUL: keep it whole */
  }
  return 1;
}

/* Byte and word tables: a step keeps only their changed run. */
static int is_table(const JNode *v) { return v->type == J_BYTES || v->type == J_WORDS; }
static size_t table_len(const JNode *v) { return v->type == J_BYTES ? v->u.bytes.n : v->u.words.n; }
static size_t elem_size(const JNode *v) { return v->type == J_BYTES ? 1 : sizeof(uint16_t); }
static unsigned char *table_data(const JNode *v) {
  return v->type == J_BYTES ? v->u.bytes.p : (unsigned char *)v->u.words.p;
}

static JNode *table_run(const JNode *v, size_t off, size_t n) {
  JNode *b = v->type == J_BYTES ? j_bytes(n) : j_words(n);
  if (b && n) memcpy(table_data(b), table_data(v) + off * elem_size(v), n * elem_size(v));
  return b;
}

/* The fields that differ between a and b (same_shape). 0: no memory. */
static int diff_fields(const JNode *a, const JNode *b, UndoPatch **out, int *count) {
  UndoPatch *p = NULL;
  int n = 0;
  size_t i;
  *out = NULL;
  *count = 0;
  for (i = 0; i < a->u.obj.n; i++) {
    const JNode *va = a->u.obj.vals[i], *vb = b->u.obj.vals[i];
    UndoPatch *grown, *q;
    if (j_equal(va, vb)) continue;
    grown = realloc(p, (size_t)(n + 1) * sizeof(UndoPatch));
    if (!grown) goto oom;
    p = grown;
    q = &p[n++];
    memset(q, 0, sizeof *q);
    q->key = malloc(a->u.obj.keys[i].len + 1);
    if (!q->key) goto oom;
    memcpy(q->key, a->u.obj.keys[i].s, a->u.obj.keys[i].len + 1);
    if (is_table(va) && va->type == vb->type && table_len(va) == table_len(vb)) {
      size_t lo = 0, hi = table_len(va), es = elem_size(va);
      const unsigned char *da = table_data(va), *db = table_data(vb);
      while (lo < hi && memcmp(da + lo * es, db + lo * es, es) == 0) lo++;
      while (hi > lo && memcmp(da + (hi - 1) * es, db + (hi - 1) * es, es) == 0) hi--;
      q->range = 1;
      q->off = lo;
      q->before = table_run(va, lo, hi - lo);
      q->after = table_run(vb, lo, hi - lo);
    } else {
      q->before = j_clone(va);
      q->after = j_clone(vb);
    }
    if (!q->before || !q->after) goto oom;
  }
  *out = p;
  *count = n;
  return 1;
oom:
  free_patches(p, n);
  return 0;
}

/* Puts the step's before (or after) values into the asset. 1 done, 0 no
   memory (nothing changed), -1 the asset no longer has those fields. */
static int apply_patches(JNode *asset, const UndoStep *s, int to_before) {
  JNode **copies;
  int i;
  for (i = 0; i < s->n_patches; i++) {
    const UndoPatch *q = &s->patches[i];
    const JNode *v = j_get(asset, q->key);
    if (!v) return -1;
    if (q->range && (v->type != q->before->type || q->off + table_len(q->before) > table_len(v)))
      return -1;
  }
  copies = calloc((size_t)s->n_patches + 1, sizeof *copies);
  if (!copies) return 0;
  for (i = 0; i < s->n_patches; i++) {
    const UndoPatch *q = &s->patches[i];
    if (q->range) continue;
    copies[i] = j_clone(to_before ? q->before : q->after);
    if (!copies[i]) {
      while (i-- > 0) j_free(copies[i]);
      free(copies);
      return 0;
    }
  }
  for (i = 0; i < s->n_patches; i++) {
    const UndoPatch *q = &s->patches[i];
    const JNode *state = to_before ? q->before : q->after;
    if (q->range) {
      JNode *v = j_get(asset, q->key);
      memcpy(table_data(v) + q->off * elem_size(v), table_data(state),
             table_len(state) * elem_size(state));
    } else {
      j_set(asset, q->key, copies[i]); /* an existing key: cannot fail */
    }
  }
  free(copies);
  return 1;
}

static void free_step(Undo *u, UndoStep *s) {
  j_free(s->before);
  j_free(s->after);
  free_patches(s->patches, s->n_patches);
  u->bytes -= s->bytes;
  s->before = s->after = NULL;
  s->patches = NULL;
  s->n_patches = 0;
  s->patched = 0;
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
  if (!h) {
    undo_cancel(u);
    return -1;
  }
  top = h->pos > 0 ? &h->steps[h->pos - 1] : NULL;
  if (group && h->group[0] && strcmp(h->group, group) == 0 && top && h->pos == h->n &&
      strcmp(top->sub_id, u->pending.sub_id) == 0) {
    /* the open group: the newest step now ends here */
    if (top->patched) {
      UndoPatch *p;
      int n, r;
      /* the state before the group: this change's before, less the group */
      r = apply_patches(u->pending.before, top, 1);
      if (r == 0) {
        undo_cancel(u);
        return -1;
      }
      if (r < 0 || !same_shape(u->pending.before, *slot)) {
        /* cannot be patches any more: keep it whole */
        after = j_clone(*slot);
        if (r < 0 || !after) {
          j_free(after);
          undo_cancel(u);
          return -1;
        }
        u->bytes -= top->bytes;
        free_patches(top->patches, top->n_patches);
        top->patches = NULL;
        top->n_patches = 0;
        top->patched = 0;
        top->before = u->pending.before;
        top->after = after;
        u->pending.before = NULL;
      } else {
        if (!diff_fields(u->pending.before, *slot, &p, &n)) {
          undo_cancel(u);
          return -1;
        }
        u->bytes -= top->bytes;
        free_patches(top->patches, top->n_patches);
        top->patches = p;
        top->n_patches = n;
      }
    } else {
      after = j_clone(*slot);
      if (!after) {
        undo_cancel(u);
        return -1;
      }
      u->bytes -= top->bytes;
      j_free(top->after);
      top->after = after;
    }
    top->bytes = step_size(top);
    u->bytes += top->bytes;
    undo_cancel(u);
    return 1;
  }
  drop_steps(u, h, h->pos, h->n); /* a new change ends the redo steps */
  if (h->n == h->cap) {
    int cap = h->cap ? h->cap * 2 : 16;
    UndoStep *grown = realloc(h->steps, (size_t)cap * sizeof(UndoStep));
    if (!grown) {
      undo_cancel(u);
      return -1;
    }
    h->steps = grown;
    h->cap = cap;
  }
  {
    UndoStep step;
    memset(&step, 0, sizeof step);
    copy_id(step.sub_id, u->pending.sub_id);
    if (!u->pending.sub_id[0] && same_shape(u->pending.before, *slot)) {
      if (!diff_fields(u->pending.before, *slot, &step.patches, &step.n_patches)) {
        undo_cancel(u);
        return -1;
      }
      step.patched = 1;
      j_free(u->pending.before);
    } else {
      step.after = j_clone(*slot);
      if (!step.after) {
        undo_cancel(u);
        return -1;
      }
      step.before = u->pending.before;
    }
    u->pending.before = NULL;
    top = &h->steps[h->n++];
    *top = step;
  }
  top->bytes = step_size(top);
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

unsigned long undo_step_seq(const Undo *u, const char *asset_id, int redo) {
  UndoHistory *h = find_hist(u, asset_id);
  if (!h) return 0;
  if (redo) return h->pos < h->n ? h->steps[h->pos].seq : 0;
  return h->pos > 0 ? h->steps[h->pos - 1].seq : 0;
}

/* Puts a copy of `state` in the step's place; drops the history if the
   part is gone (it can no longer be found). */
static int apply(Undo *u, JNode *project, UndoHistory *h, UndoStep *s, int to_before) {
  const JNode *state = to_before ? s->before : s->after;
  JNode **slot = part_slot(project, h->kind, h->asset_id, s->sub_id);
  JNode *copy;
  if (!slot) {
    undo_forget(u, h->asset_id);
    return 0;
  }
  if (s->patched) {
    int r = apply_patches(*slot, s, to_before);
    if (r < 0) {
      undo_forget(u, h->asset_id);
      return 0;
    }
    if (r == 0) return 0;
    h->group[0] = 0;
    return 1;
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
  if (!apply(u, project, h, &h->steps[h->pos - 1], 1)) return 0;
  h->pos--;
  return 1;
}

int undo_redo(Undo *u, JNode *project, const char *asset_id) {
  UndoHistory *h = find_hist(u, asset_id);
  if (!h || h->pos >= h->n) return 0;
  if (!apply(u, project, h, &h->steps[h->pos], 0)) return 0;
  h->pos++;
  return 1;
}
