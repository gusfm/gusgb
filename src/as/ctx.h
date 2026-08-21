#ifndef GBAS_CTX_H
#define GBAS_CTX_H

#include "source.h"

/*
 * The lexer reads through a stack of contexts. INCLUDE pushes a file, a macro
 * call pushes its body, REPT/FOR re-serves the same body N times, and \1 / \@ /
 * {sym} push short-lived interpolation buffers. Popping resumes the parent
 * exactly where it left off.
 *
 * Phase 1 creates only CTX_FILE; the other kinds land with the macro layer.
 */
typedef enum {
    CTX_FILE,
    CTX_MACRO,
    CTX_REPT,
    CTX_INTERP,
} ctx_kind_t;

typedef struct ctx {
    struct ctx *prev;
    ctx_kind_t kind;

    const char *start; /* first byte this context serves */
    const char *end;   /* one past the last byte */
    const char *p;     /* current read position */

    int line;         /* 1-based line within this context's file */
    int col;          /* 1-based column */
    const char *file; /* name used in diagnostics; borrowed */

    /* Where in the parent this context was pushed from, for tracebacks. */
    const char *origin_file;
    int origin_line;

    char **args; /* CTX_MACRO: \1..\9 */
    int nargs;
    unsigned uniq; /* CTX_MACRO: value substituted for \@ */

    int reps_left; /* CTX_REPT: iterations still to serve */

    /* FOR: the loop symbol is re-assigned before each iteration. */
    char *for_var;
    long for_cur;
    long for_step;

    char *owned; /* buffer to free when this context pops, or NULL */
} ctx_t;

/* Push a context serving [start,end). Returns the new top, or NULL on OOM. */
ctx_t *ctx_push(ctx_t **top, ctx_kind_t kind, const char *start, const char *end, const char *file);

/* Pop the top context, freeing anything it owns. */
void ctx_pop(ctx_t **top);

/* Pop every context. */
void ctx_clear(ctx_t **top);

/* Number of contexts on the stack (include depth). */
int ctx_depth(const ctx_t *top);

#endif /* GBAS_CTX_H */
