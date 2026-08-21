#include "ctx.h"
#include <stdlib.h>

ctx_t *ctx_push(ctx_t **top, ctx_kind_t kind, const char *start, const char *end, const char *file)
{
    ctx_t *c = calloc(1, sizeof(*c));
    if (c == NULL) {
        return NULL;
    }
    c->kind = kind;
    c->start = start;
    c->end = end;
    c->p = start;
    c->line = 1;
    c->col = 1;
    c->file = file;
    c->prev = *top;
    *top = c;
    return c;
}

void ctx_pop(ctx_t **top)
{
    ctx_t *c = *top;
    if (c == NULL) {
        return;
    }
    *top = c->prev;
    for (int i = 0; i < c->nargs; ++i) {
        free(c->args[i]);
    }
    free(c->args);
    free(c->for_var);
    free(c->owned);
    free(c);
}

void ctx_clear(ctx_t **top)
{
    while (*top != NULL) {
        ctx_pop(top);
    }
}

int ctx_depth(const ctx_t *top)
{
    int n = 0;
    for (const ctx_t *c = top; c != NULL; c = c->prev) {
        ++n;
    }
    return n;
}
