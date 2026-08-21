#include "pstream.h"
#include <stdlib.h>

void ps_init(pstream_t *p, lexer_t *lx)
{
    p->lx = lx;
    p->la1 = NULL;
    p->la2 = NULL;
}

void ps_finish(pstream_t *p)
{
    tok_destroy(p->la1);
    tok_destroy(p->la2);
    p->la1 = NULL;
    p->la2 = NULL;
}

tok_t *ps_peek(pstream_t *p)
{
    if (p->la1 == NULL) {
        p->la1 = lexer_next(p->lx);
    }
    return p->la1;
}

tok_t *ps_peek2(pstream_t *p)
{
    ps_peek(p);
    if (p->la2 == NULL) {
        p->la2 = lexer_next(p->lx);
    }
    return p->la2;
}

tok_t *ps_next(pstream_t *p)
{
    if (p->la1 != NULL) {
        tok_t *t = p->la1;
        p->la1 = p->la2;
        p->la2 = NULL;
        return t;
    }
    return lexer_next(p->lx);
}

int ps_accept(pstream_t *p, tok_type_t type)
{
    if (ps_peek(p)->type != type) {
        return 0;
    }
    tok_destroy(ps_next(p));
    return 1;
}

tok_t *ps_expect_tok(pstream_t *p, tok_type_t type)
{
    tok_t *t = ps_next(p);
    if (t->type == type) {
        return t;
    }
    char want[64], got[64];
    tok_type_str(type, want, sizeof(want));
    tok_type_str(t->type, got, sizeof(got));
    lexer_error_at(p->lx, t, "expected %s, found %s", want, got);
    tok_destroy(t);
    return NULL;
}

int ps_expect(pstream_t *p, tok_type_t type)
{
    tok_t *t = ps_expect_tok(p, type);
    if (t == NULL) {
        return 0;
    }
    tok_destroy(t);
    return 1;
}

void ps_skip_to_eol(pstream_t *p)
{
    for (;;) {
        tok_t *t = ps_peek(p);
        if (t->type == TOK_EOF) {
            return;
        }
        if (t->type == TOK_EOL) {
            tok_destroy(ps_next(p));
            return;
        }
        tok_destroy(ps_next(p));
    }
}

void ps_skip_rest_of_line(pstream_t *p)
{
    for (;;) {
        tok_t *t = ps_peek(p);
        if (t->type == TOK_EOF || t->type == TOK_EOL) {
            return;
        }
        tok_destroy(ps_next(p));
    }
}
