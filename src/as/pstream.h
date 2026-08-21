#ifndef GBAS_PSTREAM_H
#define GBAS_PSTREAM_H

#include "lexer.h"
#include "tok.h"

/*
 * Buffered token stream over the lexer, with two tokens of lookahead.
 *
 * Ownership: ps_peek()/ps_peek2() return borrowed tokens owned by the stream.
 * ps_next() transfers ownership to the caller, who must tok_destroy() it.
 * ps_accept()/ps_expect() consume and free on your behalf.
 */
typedef struct {
    lexer_t *lx;
    tok_t *la1;
    tok_t *la2;
} pstream_t;

void ps_init(pstream_t *p, lexer_t *lx);
void ps_finish(pstream_t *p);

/* Borrowed; never NULL (end of input is a TOK_EOF token). */
tok_t *ps_peek(pstream_t *p);
tok_t *ps_peek2(pstream_t *p);

/* Caller owns the returned token. */
tok_t *ps_next(pstream_t *p);

/* Consume and free the next token if it matches. Returns 1 if consumed. */
int ps_accept(pstream_t *p, tok_type_t type);

/* Like ps_accept but reports "expected X, found Y" on mismatch. */
int ps_expect(pstream_t *p, tok_type_t type);

/* Like ps_expect but hands the token back; NULL on mismatch. */
tok_t *ps_expect_tok(pstream_t *p, tok_type_t type);

/* Discard tokens through the next end of line (error recovery). */
void ps_skip_to_eol(pstream_t *p);

/*
 * Discard tokens up to but NOT including the end of line, leaving the
 * terminator for the statement loop to consume.
 */
void ps_skip_rest_of_line(pstream_t *p);

#endif /* GBAS_PSTREAM_H */
