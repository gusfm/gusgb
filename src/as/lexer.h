#ifndef GBAS_LEXER_H
#define GBAS_LEXER_H

#include "ctx.h"
#include "source.h"
#include "tok.h"

#define LEXER_MAX_INCLUDE_DEPTH 64

typedef struct {
    ctx_t *top;       /* context stack; NULL once all input is consumed */
    source_set_t *ss; /* owns every buffer the contexts read from */
    int nerrors;      /* lexical errors reported so far */
    int tok_line;     /* position of the token being produced */
    int tok_col;
    const char *tok_file;
    const char *last_pos; /* end of the most recently exhausted context */
    int quiet;            /* suppress diagnostic output; errors are still counted */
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
int lexer_push_file(lexer_t *l, const char *path, const char *relative_to);

/* Name of the file currently being read, or NULL when the stack is empty. */
const char *lexer_current_file(const lexer_t *l);

/*
 * Produce the next token. Never returns NULL: end of input yields a TOK_EOF
 * token, which the caller still owns and must tok_destroy().
 */
tok_t *lexer_next(lexer_t *l);

/* Report an error positioned at `t`, with the source line and a caret. */
void lexer_error_at(lexer_t *l, const tok_t *t, const char *fmt, ...);

#endif /* GBAS_LEXER_H */
