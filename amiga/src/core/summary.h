/*
 * What the projects page shows for a .c64pad file, read without loading the
 * whole project: a full load builds a node for every number in every map,
 * which is slow on a 68020. See c64_project_summary().
 */
#ifndef C64PAD_SUMMARY_H
#define C64PAD_SUMMARY_H

#include <stddef.h>

#include "model.h"

/* Texts are Latin-1 (see c64_to_latin1), ready to draw. */
typedef struct ProjectSummary {
  char name[80];
  char program[64];
  char designed[12];
  char updated[28]; /* updatedAt, which also sorts the list */
  long sprites, charsets, maps;
} ProjectSummary;

/*
 * Fills *out with what c64_project_load() would give for name, program,
 * dateDesigned, updatedAt and the three list lengths. The common case is a
 * single pass that allocates almost nothing. A file that is not plainly a
 * v5 project (bad JSON, another version, missing or unusual fields) goes
 * through c64_project_load() instead, so the result and message are exactly
 * that function's. Damage deep inside a project is only found on opening it.
 * full_load_ok, when not NULL, is asked first whether there is memory for a
 * full load of len bytes; a "no" gives MODEL_NO_MEMORY.
 */
ModelStatus c64_project_summary(const char *text, size_t len, ProjectSummary *out,
                                char *err, size_t errlen,
                                int (*full_load_ok)(size_t len));

#endif
