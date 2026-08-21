#include "expr.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ node ctors */

static expr_t *expr_new(expr_kind_t kind, const tok_t *at)
{
    expr_t *e = calloc(1, sizeof(*e));
    if (e == NULL) {
        return NULL;
    }
    e->kind = kind;
    if (at != NULL) {
        e->file = at->file;
        e->line = at->line;
        e->col = at->col;
    }
    return e;
}

void expr_destroy(expr_t *e)
{
    if (e == NULL) {
        return;
    }
    expr_destroy(e->lhs);
    expr_destroy(e->rhs);
    free(e->name);
    free(e);
}

static expr_t *expr_new_named(expr_kind_t kind, const tok_t *at, const char *name, int len)
{
    expr_t *e = expr_new(kind, at);
    if (e == NULL) {
        return NULL;
    }
    e->name = malloc((size_t)len + 1);
    if (e->name == NULL) {
        expr_destroy(e);
        return NULL;
    }
    memcpy(e->name, name, (size_t)len);
    e->name[len] = '\0';
    return e;
}

/* --------------------------------------------------------- precedence */

/*
 * Binary operator precedence, lowest binding first. Every level is
 * left-associative, which is what rgbasm does.
 */
/* clang-format off */
static int binop_prec(tok_type_t t)
{
    switch ((int)t) {
        case TOK_LOGOR:
            return 1;
        case TOK_LOGAND:
            return 2;
        case TOK_EQ:
        case TOK_NE:
        case TOK_LE:
        case TOK_GE:
        case '<':
        case '>':
            return 3;
        case '|':
            return 4;
        case '^':
            return 5;
        case '&':
            return 6;
        case TOK_SHL:
        case TOK_SHR:
            return 7;
        case '+':
        case '-':
            return 8;
        case '*':
        case '/':
        case '%':
            return 9;
        default:
            return 0; /* not a binary operator */
    }
}
/* clang-format on */

/* ------------------------------------------------------------- parsing */

static expr_t *parse_binary(pstream_t *ps, lexer_t *lx, const char *scope, int min_prec);

/*
 * Build a symbol-reference node, qualifying a local label with the enclosing
 * global label so that '.loop' in two different routines are distinct symbols.
 */
static expr_t *make_sym_ref(const tok_t *n, const char *scope)
{
    if (n->type != TOK_LOCAL || scope == NULL) {
        return expr_new_named(EX_SYM, n, n->sval, n->len);
    }
    size_t slen = strlen(scope);
    char *full = malloc(slen + (size_t)n->len + 1);
    if (full == NULL) {
        return NULL;
    }
    memcpy(full, scope, slen);
    memcpy(full + slen, n->sval, (size_t)n->len);
    full[slen + (size_t)n->len] = '\0';
    expr_t *e = expr_new_named(EX_SYM, n, full, (int)(slen + (size_t)n->len));
    free(full);
    return e;
}

/* FUNC ( expr ) -- HIGH and LOW take an expression. */
static expr_t *parse_unary_func(pstream_t *ps, lexer_t *lx, const char *scope, int op)
{
    tok_t *kw = ps_next(ps);
    expr_t *e = expr_new(EX_UNARY, kw);
    tok_destroy(kw);
    if (e == NULL) {
        return NULL;
    }
    e->op = op;
    if (!ps_expect(ps, '(')) {
        expr_destroy(e);
        return NULL;
    }
    e->lhs = parse_binary(ps, lx, scope, 1);
    if (e->lhs == NULL || !ps_expect(ps, ')')) {
        expr_destroy(e);
        return NULL;
    }
    return e;
}

/* FUNC ( symbol ) -- DEF and BANK take a symbol name, not a value. */
static expr_t *parse_symbol_func(pstream_t *ps, lexer_t *lx, const char *scope, expr_kind_t kind)
{
    tok_t *kw = ps_next(ps);
    tok_destroy(kw);
    if (!ps_expect(ps, '(')) {
        return NULL;
    }
    tok_t *name = ps_next(ps);
    if (name->type != TOK_IDENT && name->type != TOK_LOCAL) {
        lexer_error_at(lx, name, "expected a symbol name");
        tok_destroy(name);
        return NULL;
    }
    expr_t *e = make_sym_ref(name, scope);
    if (e != NULL) {
        e->kind = kind;
    }
    tok_destroy(name);
    if (e == NULL || !ps_expect(ps, ')')) {
        expr_destroy(e);
        return NULL;
    }
    return e;
}

static expr_t *parse_primary(pstream_t *ps, lexer_t *lx, const char *scope)
{
    tok_t *t = ps_peek(ps);

    switch ((int)t->type) {
        case TOK_NUM: {
            tok_t *n = ps_next(ps);
            expr_t *e = expr_new(EX_NUM, n);
            if (e != NULL) {
                e->num = n->ival;
            }
            tok_destroy(n);
            return e;
        }
        case TOK_IDENT:
        case TOK_LOCAL: {
            tok_t *n = ps_next(ps);
            expr_t *e = make_sym_ref(n, scope);
            tok_destroy(n);
            return e;
        }
        case '@': {
            tok_t *n = ps_next(ps);
            expr_t *e = expr_new(EX_PC, n);
            tok_destroy(n);
            return e;
        }
        case '(': {
            tok_destroy(ps_next(ps));
            expr_t *e = parse_binary(ps, lx, scope, 1);
            if (e == NULL || !ps_expect(ps, ')')) {
                expr_destroy(e);
                return NULL;
            }
            return e;
        }
        case TOK_KW_HIGH:
            return parse_unary_func(ps, lx, scope, TOK_KW_HIGH);
        case TOK_KW_LOW:
            return parse_unary_func(ps, lx, scope, TOK_KW_LOW);
        case TOK_KW_DEF:
            return parse_symbol_func(ps, lx, scope, EX_DEF);
        case TOK_KW_BANK:
            return parse_symbol_func(ps, lx, scope, EX_BANK);
        default:
            break;
    }

    char got[64];
    tok_type_str(t->type, got, sizeof(got));
    lexer_error_at(lx, t, "expected an expression, found %s", got);
    return NULL;
}

static expr_t *parse_unary(pstream_t *ps, lexer_t *lx, const char *scope)
{
    tok_t *t = ps_peek(ps);
    int op = (int)t->type;

    if (op == '-' || op == '+' || op == '~' || op == '!') {
        tok_t *o = ps_next(ps);
        expr_t *e = expr_new(EX_UNARY, o);
        tok_destroy(o);
        if (e == NULL) {
            return NULL;
        }
        e->op = op;
        e->lhs = parse_unary(ps, lx, scope);
        if (e->lhs == NULL) {
            expr_destroy(e);
            return NULL;
        }
        return e;
    }
    return parse_primary(ps, lx, scope);
}

static expr_t *parse_binary(pstream_t *ps, lexer_t *lx, const char *scope, int min_prec)
{
    expr_t *lhs = parse_unary(ps, lx, scope);
    if (lhs == NULL) {
        return NULL;
    }

    for (;;) {
        tok_t *t = ps_peek(ps);
        int prec = binop_prec(t->type);
        if (prec == 0 || prec < min_prec) {
            break;
        }
        tok_t *op = ps_next(ps);
        expr_t *node = expr_new(EX_BINARY, op);
        int optype = (int)op->type;
        tok_destroy(op);
        if (node == NULL) {
            expr_destroy(lhs);
            return NULL;
        }
        node->op = optype;
        node->lhs = lhs;
        /* prec + 1 makes every level left-associative. */
        node->rhs = parse_binary(ps, lx, scope, prec + 1);
        if (node->rhs == NULL) {
            expr_destroy(node);
            return NULL;
        }
        lhs = node;
    }
    return lhs;
}

expr_t *expr_parse(pstream_t *ps, lexer_t *lx, const char *local_scope)
{
    return parse_binary(ps, lx, local_scope, 1);
}

/* ---------------------------------------------------------- evaluation */

void expr_eval_init(expr_eval_t *ev, symtab_t *st)
{
    ev->st = st;
    ev->pc = 0;
    ev->pc_valid = 0;
    ev->label_addr = NULL;
    ev->ud = NULL;
    ev->undef_name = NULL;
    ev->err_at = NULL;
}

const char *expr_strerror(expr_status_t st)
{
    switch (st) {
        case EXPR_OK:
            return "ok";
        case EXPR_UNDEFINED:
            return "undefined symbol";
        case EXPR_DIV_ZERO:
            return "division by zero";
        case EXPR_UNSUPPORTED:
            return "unsupported in this context";
        case EXPR_UNPLACED:
            return "the address is not known until sections are placed";
    }
    return "unknown error";
}

static expr_status_t eval_symbol(const expr_t *e, expr_eval_t *ev, long *out)
{
    sym_t *s = symtab_lookup(ev->st, e->name, (int)strlen(e->name));
    if (s == NULL || !s->defined) {
        ev->undef_name = e->name;
        ev->err_at = e;
        return EXPR_UNDEFINED;
    }
    if (s->kind == SYM_LABEL) {
        if (ev->label_addr == NULL) {
            *out = s->offset;
            return EXPR_OK;
        }
        if (ev->label_addr(s, ev->ud, out) != 0) {
            ev->undef_name = e->name;
            ev->err_at = e;
            return EXPR_UNPLACED;
        }
        return EXPR_OK;
    }
    if (s->kind == SYM_CONST) {
        *out = s->value;
        return EXPR_OK;
    }
    ev->err_at = e;
    return EXPR_UNSUPPORTED;
}

/* clang-format off */
static expr_status_t eval_binary(const expr_t *e, long a, long b, expr_eval_t *ev, long *out)
{
    switch (e->op) {
        case '+': *out = a + b; return EXPR_OK;
        case '-': *out = a - b; return EXPR_OK;
        case '*': *out = a * b; return EXPR_OK;
        case '/':
        case '%':
            if (b == 0) {
                ev->err_at = e;
                return EXPR_DIV_ZERO;
            }
            *out = e->op == '/' ? a / b : a % b;
            return EXPR_OK;
        case '&': *out = a & b; return EXPR_OK;
        case '|': *out = a | b; return EXPR_OK;
        case '^': *out = a ^ b; return EXPR_OK;
        case TOK_SHL: *out = a << b; return EXPR_OK;
        case TOK_SHR: *out = a >> b; return EXPR_OK;
        case '<': *out = a < b; return EXPR_OK;
        case '>': *out = a > b; return EXPR_OK;
        case TOK_LE: *out = a <= b; return EXPR_OK;
        case TOK_GE: *out = a >= b; return EXPR_OK;
        case TOK_EQ: *out = a == b; return EXPR_OK;
        case TOK_NE: *out = a != b; return EXPR_OK;
        case TOK_LOGAND: *out = (a && b); return EXPR_OK;
        case TOK_LOGOR: *out = (a || b); return EXPR_OK;
        default:
            ev->err_at = e;
            return EXPR_UNSUPPORTED;
    }
}
/* clang-format on */

expr_status_t expr_eval(const expr_t *e, expr_eval_t *ev, long *out)
{
    expr_status_t st;
    long a = 0, b = 0;

    if (e == NULL) {
        return EXPR_UNSUPPORTED;
    }

    switch (e->kind) {
        case EX_NUM:
            *out = e->num;
            return EXPR_OK;

        case EX_SYM:
            return eval_symbol(e, ev, out);

        case EX_PC:
            if (!ev->pc_valid) {
                ev->err_at = e;
                return EXPR_UNSUPPORTED;
            }
            *out = ev->pc;
            return EXPR_OK;

        case EX_DEF: {
            /* DEF() asks whether a symbol exists; it never fails. */
            sym_t *s = symtab_lookup(ev->st, e->name, (int)strlen(e->name));
            *out = (s != NULL && s->defined) ? 1 : 0;
            return EXPR_OK;
        }

        case EX_BANK: {
            sym_t *s = symtab_lookup(ev->st, e->name, (int)strlen(e->name));
            if (s == NULL || !s->defined) {
                ev->undef_name = e->name;
                ev->err_at = e;
                return EXPR_UNDEFINED;
            }
            /* Only ROM0 exists for now, so every symbol is in bank 0. */
            *out = 0;
            return EXPR_OK;
        }

        case EX_UNARY:
            st = expr_eval(e->lhs, ev, &a);
            if (st != EXPR_OK) {
                return st;
            }
            switch (e->op) {
                case '-':
                    *out = -a;
                    return EXPR_OK;
                case '+':
                    *out = a;
                    return EXPR_OK;
                case '~':
                    *out = ~a;
                    return EXPR_OK;
                case '!':
                    *out = !a;
                    return EXPR_OK;
                case TOK_KW_HIGH:
                    *out = (a >> 8) & 0xff;
                    return EXPR_OK;
                case TOK_KW_LOW:
                    *out = a & 0xff;
                    return EXPR_OK;
                default:
                    ev->err_at = e;
                    return EXPR_UNSUPPORTED;
            }

        case EX_BINARY:
            st = expr_eval(e->lhs, ev, &a);
            if (st != EXPR_OK) {
                return st;
            }
            st = expr_eval(e->rhs, ev, &b);
            if (st != EXPR_OK) {
                return st;
            }
            return eval_binary(e, a, b, ev, out);
    }

    ev->err_at = e;
    return EXPR_UNSUPPORTED;
}

void expr_fold(expr_t *e, symtab_t *st)
{
    if (e == NULL) {
        return;
    }

    if (e->kind == EX_SYM) {
        sym_t *s = symtab_lookup(st, e->name, (int)strlen(e->name));
        if (s != NULL && s->defined && s->kind == SYM_CONST) {
            e->kind = EX_NUM;
            e->num = s->value;
            free(e->name);
            e->name = NULL;
        }
        return;
    }
    if (e->kind == EX_DEF) {
        sym_t *s = symtab_lookup(st, e->name, (int)strlen(e->name));
        long v = (s != NULL && s->defined) ? 1 : 0;
        e->kind = EX_NUM;
        e->num = v;
        free(e->name);
        e->name = NULL;
        return;
    }

    expr_fold(e->lhs, st);
    expr_fold(e->rhs, st);

    /* Collapse a node whose operands are now literal. */
    if (e->kind == EX_UNARY && e->lhs != NULL && e->lhs->kind == EX_NUM) {
        expr_eval_t ev;
        long v = 0;
        expr_eval_init(&ev, st);
        if (expr_eval(e, &ev, &v) == EXPR_OK) {
            expr_destroy(e->lhs);
            e->lhs = NULL;
            e->kind = EX_NUM;
            e->num = v;
        }
        return;
    }
    if (e->kind == EX_BINARY && e->lhs != NULL && e->rhs != NULL && e->lhs->kind == EX_NUM &&
        e->rhs->kind == EX_NUM) {
        expr_eval_t ev;
        long v = 0;
        expr_eval_init(&ev, st);
        if (expr_eval(e, &ev, &v) == EXPR_OK) {
            expr_destroy(e->lhs);
            expr_destroy(e->rhs);
            e->lhs = NULL;
            e->rhs = NULL;
            e->kind = EX_NUM;
            e->num = v;
        }
    }
}
