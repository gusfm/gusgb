#ifndef GBAS_LEXER_H
#define GBAS_LEXER_H

#include "ctx.h"
#include "source.h"
#include "symtab.h"
#include "tok.h"

#define LEXER_MAX_INCLUDE_DEPTH 64

typedef struct {
    ctx_t *top;       /* context stack; NULL once all input is consumed */
    source_set_t *ss; /* owns every buffer the contexts read from */
    int nerrors;      /* lexical errors reported so far */
    int tok_line;     /* position of the token being produced */
    int tok_col;
    const char *tok_file;
    const char *last_pos;  /* end of the most recently exhausted context */
    int quiet;             /* suppress diagnostic output; errors are still counted */
    symtab_t *st;          /* for {sym} interpolation and FOR; borrowed, may be NULL */
    unsigned uniq_counter; /* supplies \@ */
    char **owned;          /* identifier text built by expansion; freed on finish */
    size_t nowned;
    size_t owned_cap;
} lexer_t;

void lexer_init(lexer_t *l, source_set_t *ss);
void lexer_finish(lexer_t *l);

/* Push a source buffer as the innermost context. Returns 0 on success. */
int lexer_push_source(lexer_t *l, source_t *src);

/*
 * Resolve and push an INCLUDEd file. `relative_to` is the including file's
 * name, or NULL. Returns 0 on success, -1 if the file cannot be opened or the
 * include depth limit is exceeded.
 */
int lexer_push_file(lexer_t *l, const char *path, const char *relative_to, int from_line);

/* Name of the file currently being read, or NULL when the stack is empty. */
const char *lexer_current_file(const lexer_t *l);

/*
 * Produce the next token. Never returns NULL: end of input yields a TOK_EOF
 * token, which the caller still owns and must tok_destroy().
 */
tok_t *lexer_next(lexer_t *l);

/* Report an error positioned at `t`, with the source line and a caret. */
void lexer_error_at(lexer_t *l, const tok_t *t, const char *fmt, ...);

/*
 * Push a macro body. `args` and its strings are taken over by the context.
 * `uniq` is the value \@ expands to inside this invocation.
 */
int lexer_push_macro(lexer_t *l, const char *body, size_t len, char **args, int nargs,
                     unsigned uniq, const char *file);

/* Record where the innermost context was pushed from, for tracebacks. */
void lexer_set_origin(lexer_t *l, const char *file, int line);

/* Push a body to be served `count` times. */
int lexer_push_rept(lexer_t *l, const char *body, size_t len, int count, const char *file);

/*
 * Push a FOR body: like REPT, but `var` is set to the current value before
 * each iteration. `var` is taken over by the context.
 */
int lexer_push_for(lexer_t *l, const char *body, size_t len, int count, char *var, long start,
                   long step, const char *file);

/* Allocate a fresh value for \@. */
unsigned lexer_next_uniq(lexer_t *l);

/*
 * Capture raw source from the current position up to a line whose first word
 * is `close_kw`, then skip past that line. When `open_kw`/`open_kw2` are
 * given, matching lines nest. Returns 0 on success, -1 if the closer is
 * missing. The span points into the source buffer and stays valid.
 */
int lexer_capture_block(lexer_t *l, const char *open_kw, const char *open_kw2, const char *close_kw,
                        const char **start, size_t *len);

/* True when the lexer has no input left. */
int lexer_at_eof(const lexer_t *l);

#endif /* GBAS_LEXER_H */
