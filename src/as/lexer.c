#include "lexer.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lexer_init(lexer_t *l, source_set_t *ss)
{
    l->top = NULL;
    l->ss = ss;
    l->nerrors = 0;
    l->tok_line = 1;
    l->tok_col = 1;
    l->tok_file = NULL;
    l->last_pos = NULL;
    l->quiet = 0;
    l->st = NULL;
    l->uniq_counter = 0;
    l->owned = NULL;
    l->nowned = 0;
    l->owned_cap = 0;
}

/*
 * Text built by expanding \@ or {sym} inside an identifier cannot be a slice
 * of any source buffer, so the lexer keeps it alive here for as long as the
 * tokens that point into it.
 */
static const char *lexer_keep(lexer_t *l, const char *text, size_t len)
{
    if (l->nowned == l->owned_cap) {
        size_t cap = l->owned_cap == 0 ? 16 : l->owned_cap * 2;
        char **p = realloc(l->owned, cap * sizeof(*p));
        if (p == NULL) {
            return NULL;
        }
        l->owned = p;
        l->owned_cap = cap;
    }
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, text, len);
    copy[len] = '\0';
    l->owned[l->nowned++] = copy;
    return copy;
}

int lexer_at_eof(const lexer_t *l)
{
    return l->top == NULL;
}

unsigned lexer_next_uniq(lexer_t *l)
{
    return ++l->uniq_counter;
}

int lexer_push_macro(lexer_t *l, const char *body, size_t len, char **args, int nargs,
                     unsigned uniq, const char *file)
{
    ctx_t *c = ctx_push(&l->top, CTX_MACRO, body, body + len, file);
    if (c == NULL) {
        return -1;
    }
    c->args = args;
    c->nargs = nargs;
    c->uniq = uniq;
    return 0;
}

int lexer_push_rept(lexer_t *l, const char *body, size_t len, int count, const char *file)
{
    if (count <= 0) {
        return 0; /* a zero-iteration REPT contributes nothing */
    }
    ctx_t *c = ctx_push(&l->top, CTX_REPT, body, body + len, file);
    if (c == NULL) {
        return -1;
    }
    c->reps_left = count;
    return 0;
}

/* Assign the FOR loop symbol for the iteration about to be served. */
static void for_set_var(lexer_t *l, ctx_t *c)
{
    if (l->st == NULL || c->for_var == NULL) {
        return;
    }
    sym_t *s = symtab_intern(l->st, c->for_var, (int)strlen(c->for_var));
    if (s != NULL) {
        s->kind = SYM_CONST;
        s->value = c->for_cur;
        s->defined = 1;
        s->redefinable = 1;
    }
}

int lexer_push_for(lexer_t *l, const char *body, size_t len, int count, char *var, long start,
                   long step, const char *file)
{
    if (count <= 0) {
        free(var);
        return 0;
    }
    ctx_t *c = ctx_push(&l->top, CTX_REPT, body, body + len, file);
    if (c == NULL) {
        free(var);
        return -1;
    }
    c->reps_left = count;
    c->for_var = var;
    c->for_cur = start;
    c->for_step = step;
    for_set_var(l, c);
    return 0;
}

/* Push a generated fragment spliced into the token stream. Takes `text`. */
static int lexer_push_interp(lexer_t *l, char *text, size_t len)
{
    ctx_t *c = ctx_push(&l->top, CTX_INTERP, text, text + len, l->top ? l->top->file : NULL);
    if (c == NULL) {
        free(text);
        return -1;
    }
    c->owned = text;
    if (l->top->prev != NULL) {
        /* Keep reporting positions against the file the fragment came from. */
        c->line = l->top->prev->line;
        c->col = l->top->prev->col;
    }
    return 0;
}

void lexer_finish(lexer_t *l)
{
    ctx_clear(&l->top);
    for (size_t i = 0; i < l->nowned; ++i) {
        free(l->owned[i]);
    }
    free(l->owned);
    l->owned = NULL;
    l->nowned = 0;
    l->owned_cap = 0;
}

int lexer_push_source(lexer_t *l, source_t *src)
{
    if (ctx_depth(l->top) >= LEXER_MAX_INCLUDE_DEPTH) {
        return -1;
    }
    return ctx_push(&l->top, CTX_FILE, src->buf, src->buf + src->len, src->name) ? 0 : -1;
}

void lexer_set_origin(lexer_t *l, const char *file, int line)
{
    if (l->top != NULL) {
        l->top->origin_file = file;
        l->top->origin_line = line;
    }
}

int lexer_push_file(lexer_t *l, const char *path, const char *relative_to, int from_line)
{
    source_t *src = source_load(l->ss, path, relative_to);
    if (src == NULL) {
        return -1;
    }
    if (lexer_push_source(l, src) != 0) {
        return -1;
    }
    lexer_set_origin(l, relative_to, from_line);
    return 0;
}

const char *lexer_current_file(const lexer_t *l)
{
    return l->top != NULL ? l->top->file : NULL;
}

/* ---------------------------------------------------------------- reading */

/* Characters remaining in the top context. */
static size_t ctx_avail(const ctx_t *c)
{
    return (size_t)(c->end - c->p);
}

/* Look `ahead` characters into the current context; -1 past its end. */
static int lex_peek(const lexer_t *l, size_t ahead)
{
    const ctx_t *c = l->top;
    if (c == NULL || ctx_avail(c) <= ahead) {
        return -1;
    }
    return (unsigned char)c->p[ahead];
}

/* Consume one character from the current context, tracking line/column. */
static int lex_advance(lexer_t *l)
{
    ctx_t *c = l->top;
    int ch = (unsigned char)*c->p++;
    if (ch == '\n') {
        c->line++;
        c->col = 1;
    } else {
        c->col++;
    }
    return ch;
}

/* Consume `n` characters. */
static void lex_skip(lexer_t *l, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        lex_advance(l);
    }
}

static tok_t *make_tok(lexer_t *l, tok_type_t type, const char *start, const char *end)
{
    return tok_create(type, start, end, l->tok_line, l->tok_col, l->tok_file);
}

/*
 * A zero-width token (EOF/EOL synthesised at a context boundary). It is
 * anchored at the end of the last buffer read so that an error reported
 * against it can still locate and print the offending source line.
 */
static tok_t *make_marker(lexer_t *l, tok_type_t type)
{
    const char *at = l->last_pos != NULL ? l->last_pos : "";
    return tok_create(type, at, at, l->tok_line, l->tok_col, l->tok_file);
}

/* ------------------------------------------------------------- characters */

static int is_ident_start(int c)
{
    return isalpha(c) || c == '_';
}

static int is_ident_char(int c)
{
    /* rgbasm allows # and @ inside symbol names. */
    return isalnum(c) || c == '_' || c == '#' || c == '@';
}

static int digit_value(int c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* --------------------------------------------------------------- literals */

/*
 * Read a number in `base`, skipping '_' separators. The token's text spans
 * from `start` (the prefix) through the final digit; ival holds the value.
 */
static tok_t *read_number_base(lexer_t *l, const char *start, int base)
{
    long value = 0;
    int ndigits = 0;

    for (;;) {
        int c = lex_peek(l, 0);
        if (c == '_') {
            lex_advance(l);
            continue;
        }
        int d = digit_value(c);
        if (c < 0 || d < 0 || d >= base) {
            break;
        }
        value = value * base + d;
        ndigits++;
        lex_advance(l);
    }

    tok_t *t = make_tok(l, ndigits > 0 ? TOK_NUM : TOK_INVALID, start, l->top->p);
    if (t != NULL) {
        t->ival = value;
    }
    return t;
}

/* Decode one escape sequence body (the character after the backslash). */
/* clang-format off */
static int escape_value(int c)
{
    switch (c) {
        case 'n': return '\n';
        case 'r': return '\r';
        case 't': return '\t';
        case '0': return '\0';
        case '\\': return '\\';
        case '"': return '"';
        case '\'': return '\'';
        default: return c;
    }
}
/* clang-format on */

/* 'a' or '\n' -> a TOK_NUM holding the character code. */
static tok_t *read_char_literal(lexer_t *l)
{
    const char *start = l->top->p;
    lex_advance(l); /* opening quote */

    int value = 0;
    int c = lex_peek(l, 0);
    if (c < 0 || c == '\n') {
        return make_tok(l, TOK_INVALID, start, l->top->p);
    }
    if (c == '\\') {
        lex_advance(l);
        int esc = lex_peek(l, 0);
        if (esc < 0) {
            return make_tok(l, TOK_INVALID, start, l->top->p);
        }
        value = escape_value(esc);
        lex_advance(l);
    } else {
        value = c;
        lex_advance(l);
    }

    if (lex_peek(l, 0) != '\'') {
        return make_tok(l, TOK_INVALID, start, l->top->p);
    }
    lex_advance(l); /* closing quote */

    tok_t *t = make_tok(l, TOK_NUM, start, l->top->p);
    if (t != NULL) {
        t->ival = value;
    }
    return t;
}

/*
 * "text" -> TOK_STRING whose slice spans the contents, quotes excluded.
 * Escapes are left raw; tok_string_decode() resolves them.
 */
static tok_t *read_string(lexer_t *l)
{
    lex_advance(l); /* opening quote */
    const char *start = l->top->p;

    for (;;) {
        int c = lex_peek(l, 0);
        if (c < 0 || c == '\n') {
            /* Unterminated: report the span we did read. */
            return make_tok(l, TOK_INVALID, start, l->top->p);
        }
        if (c == '\\' && lex_peek(l, 1) >= 0) {
            lex_skip(l, 2);
            continue;
        }
        if (c == '"') {
            break;
        }
        lex_advance(l);
    }

    const char *end = l->top->p;
    lex_advance(l); /* closing quote */
    return make_tok(l, TOK_STRING, start, end);
}

/* Defined below; both consume source and write the replacement text. */
static int macro_arg_text(lexer_t *l, char *out, size_t cap, size_t *outlen);
static int interp_text(lexer_t *l, char *out, size_t cap, size_t *outlen);

/*
 * Read an identifier, expanding any \1 / \@ / {sym} that appears inside it.
 * rgbasm glues the expansion to the surrounding characters, so `Wait\@` is
 * the single symbol `Wait_u1` rather than three tokens. As long as nothing
 * expands, the token stays a zero-copy slice of the source; when something
 * does, the assembled name is kept in the lexer's arena.
 */
static tok_t *read_name(lexer_t *l, int local)
{
    const char *start = l->top->p;
    char buf[512];
    size_t n = 0;
    int expanded = 0;

    if (local) {
        buf[n++] = (char)lex_advance(l); /* '.' */
    }

    for (;;) {
        int c = lex_peek(l, 0);

        if (is_ident_char(c)) {
            if (n + 1 < sizeof(buf)) {
                buf[n++] = (char)lex_advance(l);
            } else {
                lex_advance(l);
            }
            continue;
        }
        if (c == '\\' || c == '{') {
            size_t len = 0;
            int ok = (c == '\\') ? macro_arg_text(l, buf + n, sizeof(buf) - n, &len)
                                 : interp_text(l, buf + n, sizeof(buf) - n, &len);
            if (ok != 0) {
                break;
            }
            n += len;
            expanded = 1;
            continue;
        }
        break;
    }

    if (!expanded) {
        const char *end = l->top->p;
        return make_tok(l, local ? TOK_LOCAL : tok_keyword(start, (int)(end - start)), start, end);
    }

    const char *kept = lexer_keep(l, buf, n);
    if (kept == NULL) {
        return make_tok(l, TOK_INVALID, start, l->top->p);
    }
    tok_type_t type = local ? TOK_LOCAL : tok_keyword(kept, (int)n);
    return tok_create(type, kept, kept + n, l->tok_line, l->tok_col, l->tok_file);
}

/* The innermost macro invocation, which supplies \1..\9 and \@. */
static ctx_t *enclosing_macro(lexer_t *l)
{
    for (ctx_t *c = l->top; c != NULL; c = c->prev) {
        if (c->kind == CTX_MACRO) {
            return c;
        }
    }
    return NULL;
}

/*
 * Expand \1..\9 or \@ by splicing the argument text in as a new context, so
 * the caller sees the argument's tokens rather than a placeholder. Returns 0
 * when something was pushed, -1 when the reference is not usable.
 */
static int macro_arg_text(lexer_t *l, char *out, size_t cap, size_t *outlen)
{
    const char *start = l->top->p;
    lex_advance(l); /* the backslash */
    int c = lex_peek(l, 0);
    int index;

    if (c >= '1' && c <= '9') {
        index = c - '0';
    } else if (c == '@') {
        index = 0;
    } else {
        l->top->p = start; /* not a macro reference after all */
        return -1;
    }
    lex_advance(l);

    ctx_t *m = enclosing_macro(l);
    if (m == NULL) {
        return -1;
    }

    if (index == 0) {
        int n = snprintf(out, cap, "_u%u", m->uniq);
        *outlen = n > 0 ? (size_t)n : 0;
        return 0;
    }

    /* Referring past the last argument yields nothing, as in rgbasm. */
    if (index > m->nargs) {
        *outlen = 0;
        return 0;
    }
    size_t len = strlen(m->args[index - 1]);
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(out, m->args[index - 1], len);
    out[len] = '\0';
    *outlen = len;
    return 0;
}

static int expand_macro_arg(lexer_t *l)
{
    char buf[512];
    size_t len = 0;
    if (macro_arg_text(l, buf, sizeof(buf), &len) != 0) {
        return -1;
    }
    if (len == 0) {
        return 0; /* nothing to splice */
    }
    char *text = malloc(len + 1);
    if (text == NULL) {
        return -1;
    }
    memcpy(text, buf, len + 1);
    return lexer_push_interp(l, text, len);
}

/*
 * Expand {sym} / {d:sym} / {x:sym}: the symbol's value, formatted and spliced
 * into the source. This is why the macro layer cannot be a pass that runs
 * before assembly -- the value only exists once symbols are known.
 */
static int interp_text(lexer_t *l, char *out, size_t cap, size_t *outlen)
{
    lex_advance(l); /* '{' */

    char spec = 'd';
    if (lex_peek(l, 1) == ':') {
        spec = (char)lex_peek(l, 0);
        lex_skip(l, 2);
    }

    char name[128];
    size_t n = 0;
    while (lex_peek(l, 0) >= 0 && lex_peek(l, 0) != '}' && lex_peek(l, 0) != '\n' &&
           n + 1 < sizeof(name)) {
        name[n++] = (char)lex_advance(l);
    }
    name[n] = '\0';
    if (lex_peek(l, 0) != '}') {
        return -1;
    }
    lex_advance(l); /* '}' */

    if (l->st == NULL || n == 0) {
        return -1;
    }
    sym_t *s = symtab_lookup(l->st, name, (int)n);
    if (s == NULL || !s->defined) {
        return -1;
    }

    int len;
    if (s->kind == SYM_STRING && s->text != NULL) {
        len = (int)(s->text_len < cap - 1 ? s->text_len : cap - 1);
        memcpy(out, s->text, (size_t)len);
        out[len] = '\0';
        *outlen = (size_t)len;
        return 0;
    }
    if (spec == 'x') {
        len = snprintf(out, cap, "%lx", s->value);
    } else if (spec == 'X') {
        len = snprintf(out, cap, "%lX", s->value);
    } else {
        len = snprintf(out, cap, "%ld", s->value);
    }
    *outlen = len > 0 ? (size_t)len : 0;
    return 0;
}

static int expand_interpolation(lexer_t *l)
{
    char buf[256];
    size_t len = 0;
    if (interp_text(l, buf, sizeof(buf), &len) != 0) {
        return -1;
    }
    if (len == 0) {
        return 0;
    }
    char *text = malloc(len + 1);
    if (text == NULL) {
        return -1;
    }
    memcpy(text, buf, len + 1);
    return lexer_push_interp(l, text, len);
}

/* ------------------------------------------------------------ whitespace */

/*
 * Skip blanks, comments and backslash-newline continuations within the
 * current context. Returns when the next character is significant, or when
 * the context is exhausted.
 */
static void skip_blanks(lexer_t *l)
{
    for (;;) {
        int c = lex_peek(l, 0);
        if (c == ' ' || c == '\t' || c == '\r') {
            lex_advance(l);
            continue;
        }
        if (c == ';') {
            while (lex_peek(l, 0) >= 0 && lex_peek(l, 0) != '\n') {
                lex_advance(l);
            }
            continue;
        }
        /* Line continuation: backslash then end of line. */
        if (c == '\\') {
            size_t ahead = 1;
            while (lex_peek(l, ahead) == ' ' || lex_peek(l, ahead) == '\t' ||
                   lex_peek(l, ahead) == '\r') {
                ahead++;
            }
            if (lex_peek(l, ahead) == '\n') {
                lex_skip(l, ahead + 1);
                continue;
            }
        }
        return;
    }
}

/* ------------------------------------------------------------- main loop */

tok_t *lexer_next(lexer_t *l)
{
    for (;;) {
        if (l->top == NULL) {
            return make_marker(l, TOK_EOF);
        }

        skip_blanks(l);

        if (ctx_avail(l->top) == 0) {
            /* A REPT body is served again until its count runs out. */
            if (l->top->kind == CTX_REPT && l->top->reps_left > 1) {
                l->top->reps_left--;
                l->top->p = l->top->start;
                l->top->line = 1;
                l->top->col = 1;
                if (l->top->for_var != NULL) {
                    l->top->for_cur += l->top->for_step;
                    for_set_var(l, l->top);
                }
                continue;
            }
            ctx_kind_t kind = l->top->kind;
            /*
             * Files, macro bodies and REPT bodies end a statement, so that a
             * statement can never span a context boundary; an interpolated
             * fragment is spliced mid-expression and must not. When the text
             * already ended with a newline the terminator was emitted, so
             * suppress the synthetic one and keep exactly one EOL per line.
             */
            /*
             * Inject a terminator only when this context actually produced
             * text that did not already end in a newline. An empty context
             * has no statement to terminate.
             */
            int needs_eol = l->top->p > l->top->start && l->top->p[-1] != '\n';
            l->last_pos = l->top->p;
            l->tok_line = l->top->line;
            l->tok_col = l->top->col;
            l->tok_file = l->top->file;
            ctx_pop(&l->top);
            if (kind != CTX_INTERP && needs_eol) {
                return make_marker(l, TOK_EOL);
            }
            continue;
        }

        l->tok_line = l->top->line;
        l->tok_col = l->top->col;
        l->tok_file = l->top->file;

        const char *start = l->top->p;
        int c = lex_peek(l, 0);
        int c2 = lex_peek(l, 1);

        if (c == '\n') {
            lex_advance(l);
            return make_tok(l, TOK_EOL, start, l->top->p);
        }

        /* Numbers ------------------------------------------------------- */
        if (c == '$') {
            lex_advance(l);
            return read_number_base(l, start, 16);
        }
        /* '%' and '&' double as operators; a digit immediately after makes
         * them a literal prefix, which is the rule rgbasm uses. */
        if (c == '%' && (c2 == '0' || c2 == '1')) {
            lex_advance(l);
            return read_number_base(l, start, 2);
        }
        if (c == '&' && c2 >= '0' && c2 <= '7') {
            lex_advance(l);
            return read_number_base(l, start, 8);
        }
        if (isdigit(c)) {
            if (c == '0' && (c2 == 'x' || c2 == 'X')) {
                lex_skip(l, 2);
                return read_number_base(l, start, 16);
            }
            if (c == '0' && (c2 == 'b' || c2 == 'B')) {
                lex_skip(l, 2);
                return read_number_base(l, start, 2);
            }
            return read_number_base(l, start, 10);
        }

        if (c == '"') {
            return read_string(l);
        }
        if (c == '\'') {
            return read_char_literal(l);
        }
        if (c == '\\') {
            if (expand_macro_arg(l) == 0) {
                continue; /* the argument's own tokens follow */
            }
            return make_tok(l, TOK_INVALID, start, l->top->p);
        }
        if (c == '{') {
            if (expand_interpolation(l) == 0) {
                continue;
            }
            return make_tok(l, TOK_INVALID, start, l->top->p);
        }
        if (c == '.' && is_ident_start(c2)) {
            return read_name(l, 1);
        }
        if (is_ident_start(c)) {
            tok_t *t = read_name(l, 0);
            /*
             * A string equate stands for its text: splice it in and let the
             * caller see the tokens it produces, as rgbasm does.
             */
            if (t != NULL && t->type == TOK_IDENT && l->st != NULL) {
                sym_t *s = symtab_lookup(l->st, t->sval, t->len);
                if (s != NULL && s->defined && s->kind == SYM_STRING && s->text != NULL) {
                    char *text = malloc(s->text_len + 1);
                    if (text != NULL) {
                        memcpy(text, s->text, s->text_len);
                        text[s->text_len] = '\0';
                        tok_destroy(t);
                        if (lexer_push_interp(l, text, s->text_len) == 0) {
                            continue;
                        }
                        return make_marker(l, TOK_INVALID);
                    }
                }
            }
            return t;
        }

        /* Multi-character operators -------------------------------------- */
        lex_advance(l);
        /* clang-format off */
        switch (c) {
            case '<':
                if (c2 == '<') { lex_advance(l); return make_tok(l, TOK_SHL, start, l->top->p); }
                if (c2 == '=') { lex_advance(l); return make_tok(l, TOK_LE, start, l->top->p); }
                break;
            case '>':
                if (c2 == '>') { lex_advance(l); return make_tok(l, TOK_SHR, start, l->top->p); }
                if (c2 == '=') { lex_advance(l); return make_tok(l, TOK_GE, start, l->top->p); }
                break;
            case '=':
                if (c2 == '=') { lex_advance(l); return make_tok(l, TOK_EQ, start, l->top->p); }
                break;
            case '!':
                if (c2 == '=') { lex_advance(l); return make_tok(l, TOK_NE, start, l->top->p); }
                break;
            case '&':
                if (c2 == '&') { lex_advance(l); return make_tok(l, TOK_LOGAND, start, l->top->p); }
                break;
            case '|':
                if (c2 == '|') { lex_advance(l); return make_tok(l, TOK_LOGOR, start, l->top->p); }
                break;
            default:
                break;
        }
        /* clang-format on */
        /* Single character: its ASCII code is its token type. */
        return make_tok(l, (tok_type_t)c, start, l->top->p);
    }
}

/* ----------------------------------------------------------- diagnostics */

static void lexer_print_caret(const source_t *src, const tok_t *t);
static void lexer_print_traceback(const lexer_t *l);

void lexer_error_at(lexer_t *l, const tok_t *t, const char *fmt, ...)
{
    l->nerrors++;
    if (l->quiet) {
        return;
    }

    fprintf(stderr, "%s:%d:%d: error: ", t->file ? t->file : "<input>", t->line, t->col);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);

    /*
     * Reprint the offending line with a caret when we can locate it. A macro
     * or REPT body is a copy rather than part of any source buffer, so this
     * is skipped there -- but the traceback below still runs.
     */
    source_t *src = source_find_containing(l->ss, t->sval);
    if (src != NULL) {
        lexer_print_caret(src, t);
    }
    lexer_print_traceback(l);
}

/* Show the offending source line with a caret under the column. */
static void lexer_print_caret(const source_t *src, const tok_t *t)
{
    const char *line_start = t->sval;
    while (line_start > src->buf && line_start[-1] != '\n') {
        line_start--;
    }
    const char *line_end = t->sval;
    while (line_end < src->buf + src->len && *line_end != '\n') {
        line_end++;
    }
    fprintf(stderr, "%.*s\n", (int)(line_end - line_start), line_start);
    for (int i = 1; i < t->col; ++i) {
        fputc(' ', stderr);
    }
    fputs("^\n", stderr);
}

/*
 * Walk out through the enclosing contexts so an error inside an include
 * or a macro says how it was reached, rather than naming a file the reader
 * never opened.
 */
static void lexer_print_traceback(const lexer_t *l)
{
    for (const ctx_t *c = l->top; c != NULL && c->prev != NULL; c = c->prev) {
        switch (c->kind) {
            case CTX_FILE:
                fprintf(stderr, "  included from %s:%d\n",
                        c->origin_file ? c->origin_file : "<input>", c->origin_line);
                break;
            case CTX_MACRO:
                fprintf(stderr, "  in macro %s, invoked at %s:%d\n", c->file ? c->file : "?",
                        c->origin_file ? c->origin_file : "<input>", c->origin_line);
                break;
            case CTX_REPT:
                fprintf(stderr, "  in a REPT/FOR body started at %s:%d\n",
                        c->origin_file ? c->origin_file : "<input>", c->origin_line);
                break;
            case CTX_INTERP:
                break;
        }
    }
}

/* ---------------------------------------------------------- raw capture */

/*
 * The first word of a line, ignoring leading blanks and any label that ends
 * in a colon. Returns its length, and sets *word to its start.
 */
static size_t line_first_word(const char *p, const char *end, const char **word)
{
    while (p < end && (*p == ' ' || *p == '\t')) {
        p++;
    }
    const char *w = p;
    while (p < end && (isalnum((unsigned char)*p) || *p == '_' || *p == '.')) {
        p++;
    }
    /* A label at the start of the line does not hide the directive after it. */
    if (p < end && *p == ':') {
        p++;
        while (p < end && (*p == ' ' || *p == '\t')) {
            p++;
        }
        w = p;
        while (p < end && (isalnum((unsigned char)*p) || *p == '_')) {
            p++;
        }
    }
    *word = w;
    return (size_t)(p - w);
}

static int word_is(const char *w, size_t len, const char *kw)
{
    if (kw == NULL || strlen(kw) != len) {
        return 0;
    }
    for (size_t i = 0; i < len; ++i) {
        if (tolower((unsigned char)w[i]) != kw[i]) {
            return 0;
        }
    }
    return 1;
}

int lexer_capture_block(lexer_t *l, const char *open_kw, const char *open_kw2, const char *close_kw,
                        const char **start, size_t *len)
{
    ctx_t *c = l->top;
    if (c == NULL) {
        return -1;
    }

    const char *body = c->p;
    const char *p = c->p;
    int depth = 1;

    while (p < c->end) {
        const char *line = p;
        const char *eol = p;
        while (eol < c->end && *eol != '\n') {
            eol++;
        }

        const char *word;
        size_t wlen = line_first_word(line, eol, &word);

        if (word_is(word, wlen, open_kw) || word_is(word, wlen, open_kw2)) {
            depth++;
        } else if (word_is(word, wlen, close_kw)) {
            if (--depth == 0) {
                *start = body;
                *len = (size_t)(line - body);
                /* Resume just past the closing line. */
                while (c->p < c->end && c->p < eol) {
                    lex_advance(l);
                }
                if (c->p < c->end) {
                    lex_advance(l); /* the newline */
                }
                return 0;
            }
        }

        p = eol < c->end ? eol + 1 : c->end;
    }
    return -1; /* no closing keyword before the end of the context */
}
