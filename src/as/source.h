#ifndef GBAS_SOURCE_H
#define GBAS_SOURCE_H

#include <stddef.h>

/*
 * Source buffers. Every file the assembler reads is slurped once into a
 * NUL-terminated buffer that lives until source_set_destroy(). Tokens hold
 * (pointer, length) slices into these buffers, so the buffers must outlive
 * every token derived from them.
 */

typedef struct source {
    struct source *next;
    char *name; /* path as opened, owned */
    char *buf;  /* NUL-terminated contents, owned */
    size_t len; /* length excluding the terminator */
} source_t;

typedef struct source_set source_set_t;

source_set_t *source_set_create(void);
void source_set_destroy(source_set_t *ss);

/* Append a directory to the INCLUDE search path. */
void source_add_incdir(source_set_t *ss, const char *dir);

/*
 * Load a file, searching the directory of `relative_to` first (when non-NULL),
 * then each -i directory, then the working directory. Returns NULL if the file
 * cannot be read. The same path is only read once; repeated loads return the
 * cached entry.
 */
source_t *source_load(source_set_t *ss, const char *path, const char *relative_to);

/* Register an in-memory buffer under `name`. Used by tests and by -/stdin. */
source_t *source_add_string(source_set_t *ss, const char *name, const char *text, size_t len);

/*
 * Find the buffer that `p` points into, or NULL. Used by diagnostics to bound
 * the backwards scan when reprinting the offending source line.
 */
source_t *source_find_containing(source_set_t *ss, const char *p);

#endif /* GBAS_SOURCE_H */
