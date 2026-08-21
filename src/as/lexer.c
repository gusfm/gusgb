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
}

void lexer_finish(lexer_t *l)
{
    ctx_clear(&l->top);
}

int lexer_push_source(lexer_t *l, source_t *src)
{
    if (ctx_depth(l->top) >= LEXER_MAX_INCLUDE_DEPTH) {
        return -1;
    }
    return ctx_push(&l->top, CTX_FILE, src->buf, src->buf + src->len, src->name) ? 0 : -1;
}

int lexer_push_file(lexer_t *l, const char *path, const char *relative_to)
{
    source_t *src = source_load(l->ss, path, relative_to);
    if (src == NULL) {
        return -1;
    }
    return lexer_push_source(l, src);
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

static tok_t *read_ident(lexer_t *l)
{
    const char *start = l->top->p;
    while (is_ident_char(lex_peek(l, 0))) {
        lex_advance(l);
    }
    const char *end = l->top->p;
    int len = (int)(end - start);
    return make_tok(l, tok_keyword(start, len), start, end);
}

/* .localLabel -- the leading dot is part of the name. */
static tok_t *read_local(lexer_t *l)
{
    const char *start = l->top->p;
    lex_advance(l); /* '.' */
    while (is_ident_char(lex_peek(l, 0))) {
        lex_advance(l);
    }
    return make_tok(l, TOK_LOCAL, start, l->top->p);
}

/* \1 .. \9 -> ival 1..9;  \@ -> ival 0. */
static tok_t *read_macro_arg(lexer_t *l)
{
    const char *start = l->top->p;
    lex_advance(l); /* '\\' */
    int c = lex_peek(l, 0);
    long index;
    if (c >= '1' && c <= '9') {
        index = c - '0';
    } else if (c == '@') {
        index = 0;
    } else {
        return make_tok(l, TOK_INVALID, start, l->top->p);
    }
    lex_advance(l);
    tok_t *t = make_tok(l, TOK_MACRO_ARG, start, l->top->p);
    if (t != NULL) {
        t->ival = index;
    }
    return t;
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
            int ended_on_newline = l->top->p > l->top->start && l->top->p[-1] == '\n';
            l->last_pos = l->top->p;
            l->tok_line = l->top->line;
            l->tok_col = l->top->col;
            l->tok_file = l->top->file;
            ctx_pop(&l->top);
            if (kind != CTX_INTERP && !ended_on_newline) {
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
            return read_macro_arg(l);
        }
        if (c == '.' && is_ident_start(c2)) {
            return read_local(l);
        }
        if (is_ident_start(c)) {
            return read_ident(l);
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

    /* Reprint the offending line with a caret, when we can locate it. */
    source_t *src = source_find_containing(l->ss, t->sval);
    if (src == NULL) {
        return;
    }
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
