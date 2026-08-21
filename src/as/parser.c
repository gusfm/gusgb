#include "parser.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "optab.h"

void parser_init(parser_t *p, lexer_t *lx, symtab_t *st, image_t *im, source_set_t *ss)
{
    p->lx = lx;
    p->ss = ss;
    p->st = st;
    p->im = im;
    p->cur_global = NULL;
    p->pending_include = NULL;
    p->pending_include_from = NULL;
    p->pending = PEND_NONE;
    p->pending_name = NULL;
    p->pending_macro = NULL;
    p->pending_args = NULL;
    p->pending_nargs = 0;
    p->cond_depth = 0;
    p->nerrors = 0;
    ps_init(&p->ps, lx);
}

void parser_finish(parser_t *p)
{
    ps_finish(&p->ps);
    free(p->cur_global);
    free(p->pending_include);
    free(p->pending_name);
    for (int i = 0; i < p->pending_nargs; ++i) {
        free(p->pending_args[i]);
    }
    free(p->pending_args);
    p->cur_global = NULL;
    p->pending_include = NULL;
    p->pending_name = NULL;
    p->pending_args = NULL;
    p->pending_nargs = 0;
}

static void perror_at(parser_t *p, const tok_t *t, const char *fmt, ...)
{
    va_list ap;
    char msg[256];
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    lexer_error_at(p->lx, t, "%s", msg);
    p->nerrors++;
}

/*
 * A token's position, copied out before the token is consumed. Parsing an
 * expression destroys the tokens it reads, so anything that needs to report
 * against the operand's position must snapshot it first.
 */
typedef struct {
    const char *file;
    int line;
    int col;
} srcpos_t;

static srcpos_t pos_of(const tok_t *t)
{
    srcpos_t p = {t->file, t->line, t->col};
    return p;
}

/* Report an error at a saved position. */
static void perror_pos(parser_t *p, srcpos_t at, const char *fmt, ...)
{
    va_list ap;
    char msg[256];
    tok_t t;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    memset(&t, 0, sizeof(t));
    t.type = TOK_NUM;
    t.sval = "";
    t.file = at.file;
    t.line = at.line;
    t.col = at.col;
    lexer_error_at(p->lx, &t, "%s", msg);
    p->nerrors++;
}

/* Qualify a .local name with the enclosing global label. Caller frees. */
static char *qualify(parser_t *p, const tok_t *name)
{
    if (name->type != TOK_LOCAL || p->cur_global == NULL) {
        char *s = malloc((size_t)name->len + 1);
        if (s != NULL) {
            memcpy(s, name->sval, (size_t)name->len);
            s[name->len] = '\0';
        }
        return s;
    }
    size_t glen = strlen(p->cur_global);
    char *s = malloc(glen + (size_t)name->len + 1);
    if (s != NULL) {
        memcpy(s, p->cur_global, glen);
        memcpy(s + glen, name->sval, (size_t)name->len);
        s[glen + (size_t)name->len] = '\0';
    }
    return s;
}

/* --------------------------------------------------------------- labels */

static int define_label(parser_t *p, const tok_t *name, int exported)
{
    char *full = qualify(p, name);
    if (full == NULL) {
        return -1;
    }
    sym_t *s = symtab_intern(p->st, full, (int)strlen(full));
    if (s == NULL) {
        free(full);
        return -1;
    }
    if (s->defined) {
        perror_at(p, name, "symbol '%s' is already defined at %s:%d", full, s->file ? s->file : "?",
                  s->line);
        free(full);
        return -1;
    }

    section_t *sect = image_cur_section(p->im);
    s->kind = SYM_LABEL;
    s->sect = sect;
    s->offset = sect != NULL ? (long)sect->len : 0;
    s->defined = 1;
    s->exported = exported;
    s->file = name->file;
    s->line = name->line;

    if (name->type != TOK_LOCAL) {
        free(p->cur_global);
        p->cur_global = full; /* becomes the scope for following .locals */
    } else {
        free(full);
    }
    return 0;
}

/* ---------------------------------------------------------- definitions */

/* NAME EQU expr | NAME = expr | NAME SET expr | REDEF NAME = expr */
/* NAME EQUS "text" -- the text stands in wherever NAME appears. */
static int parse_string_def(parser_t *p, const tok_t *name, int allow_redef)
{
    tok_t *str = ps_expect_tok(&p->ps, TOK_STRING);
    if (str == NULL) {
        p->nerrors++;
        return -1;
    }
    char buf[1024];
    size_t n = tok_string_decode(str, buf, sizeof(buf));
    tok_destroy(str);

    char *full = qualify(p, name);
    if (full == NULL) {
        return -1;
    }
    sym_t *s = symtab_intern(p->st, full, (int)strlen(full));
    free(full);
    if (s == NULL) {
        return -1;
    }
    if (s->defined && !s->redefinable && !allow_redef) {
        perror_at(p, name, "symbol '%.*s' is already defined", name->len, name->sval);
        return -1;
    }
    free(s->text);
    s->text = malloc(n + 1);
    if (s->text == NULL) {
        return -1;
    }
    memcpy(s->text, buf, n);
    s->text[n] = '\0';
    s->text_len = n;
    s->kind = SYM_STRING;
    s->defined = 1;
    s->redefinable = 1;
    s->file = name->file;
    s->line = name->line;
    return 0;
}

static int parse_symbol_def(parser_t *p, const tok_t *name, tok_type_t how, int allow_redef)
{
    if (how == TOK_KW_EQUS) {
        return parse_string_def(p, name, allow_redef);
    }
    expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
    if (e == NULL) {
        p->nerrors++;
        return -1;
    }

    expr_eval_t ev;
    expr_eval_init(&ev, p->st);
    long v = 0;
    expr_status_t st = expr_eval(e, &ev, &v);
    if (st != EXPR_OK) {
        /* ev.undef_name points into the tree, so report before freeing it. */
        if (st == EXPR_UNDEFINED) {
            perror_at(p, name, "undefined symbol '%s' in constant definition", ev.undef_name);
        } else {
            perror_at(p, name, "%s", expr_strerror(st));
        }
        expr_destroy(e);
        return -1;
    }
    expr_destroy(e);

    char *full = qualify(p, name);
    if (full == NULL) {
        return -1;
    }
    sym_t *s = symtab_intern(p->st, full, (int)strlen(full));
    free(full);
    if (s == NULL) {
        return -1;
    }
    if (s->defined && !s->redefinable && !allow_redef) {
        perror_at(p, name, "symbol '%.*s' is already defined", name->len, name->sval);
        return -1;
    }
    s->kind = SYM_CONST;
    s->value = v;
    s->defined = 1;
    s->redefinable = (how != TOK_KW_EQU);
    s->file = name->file;
    s->line = name->line;
    return 0;
}

/*
 * Resolve a label while parsing. A pinned section already knows its address;
 * one that still floats does not, and saying so beats reporting a
 * section-relative offset as if it were an address.
 */
static int parse_time_label_addr(const sym_t *s, void *ud, long *out)
{
    (void)ud;
    if (s->sect == NULL) {
        *out = s->offset;
        return 0;
    }
    if (s->sect->org < 0) {
        return -1;
    }
    *out = section_base(s->sect) + s->offset;
    return 0;
}

/* ----------------------------------------------------------- data bytes */

/* One item of a db/dw/dl list. `width` is 1, 2 or 4. */
static int parse_data_item(parser_t *p, int width)
{
    tok_t *t = ps_peek(&p->ps);
    srcpos_t at = pos_of(t);

    /* Strings are only meaningful byte-wise. */
    if (t->type == TOK_STRING && width == 1) {
        tok_t *s = ps_next(&p->ps);
        char buf[1024];
        size_t n = tok_string_decode(s, buf, sizeof(buf));
        tok_destroy(s);
        return image_emit_bytes(p->im, (const uint8_t *)buf, n);
    }

    size_t off = image_offset(p->im);
    expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
    if (e == NULL) {
        p->nerrors++;
        return -1;
    }
    expr_fold(e, p->st);
    patch_kind_t kind = PATCH_U16;
    if (width == 1) {
        kind = PATCH_U8;
    } else if (width == 4) {
        kind = PATCH_U32;
    }
    return image_emit_patch(p->im, kind, e, off, at.file, at.line, at.col);
}

static int parse_data(parser_t *p, int width)
{
    section_t *s = image_cur_section(p->im);
    if (s != NULL && !sect_kind_is_rom(s->kind)) {
        perror_at(p, ps_peek(&p->ps), "cannot emit data in a %s section; use ds to reserve space",
                  sect_kind_name(s->kind));
        return -1;
    }
    do {
        if (parse_data_item(p, width) != 0) {
            return -1;
        }
    } while (ps_accept(&p->ps, ','));
    return 0;
}

/* ds count[, fill] */
static int parse_ds(parser_t *p)
{
    srcpos_t at = pos_of(ps_peek(&p->ps));
    expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
    if (e == NULL) {
        p->nerrors++;
        return -1;
    }
    expr_eval_t ev;
    expr_eval_init(&ev, p->st);
    ev.pc = image_pc(p->im);
    ev.pc_valid = 1;
    ev.label_addr = parse_time_label_addr;
    long count = 0;
    expr_status_t st = expr_eval(e, &ev, &count);
    expr_destroy(e);
    if (st != EXPR_OK) {
        perror_pos(p, at, "ds count must be known here: %s",
                   st == EXPR_UNDEFINED ? "undefined symbol" : expr_strerror(st));
        return -1;
    }
    if (count < 0) {
        perror_pos(p, at, "ds count %ld is negative", count);
        return -1;
    }

    long fill = 0;
    if (ps_accept(&p->ps, ',')) {
        srcpos_t fat = pos_of(ps_peek(&p->ps));
        expr_t *fe = expr_parse(&p->ps, p->lx, p->cur_global);
        if (fe == NULL) {
            p->nerrors++;
            return -1;
        }
        expr_eval_init(&ev, p->st);
        st = expr_eval(fe, &ev, &fill);
        expr_destroy(fe);
        if (st != EXPR_OK) {
            perror_pos(p, fat, "ds fill value must be known here");
            return -1;
        }
    }
    return image_reserve(p->im, (size_t)count, (uint8_t)fill);
}

/* Defined with the macro layer below. */
static int const_expr(parser_t *p, srcpos_t at, const char *what, long *out);

/* ------------------------------------------------------- diagnostics */

/*
 * Print the operands of PRINT/PRINTLN, or build the message for
 * WARN/FAIL/ASSERT. Strings print literally; expressions print their value.
 */
static int print_operands(parser_t *p, FILE *out)
{
    if (ps_peek(&p->ps)->type == TOK_EOL || ps_peek(&p->ps)->type == TOK_EOF) {
        return 0;
    }
    do {
        tok_t *t = ps_peek(&p->ps);
        if (t->type == TOK_STRING) {
            tok_t *s = ps_next(&p->ps);
            char buf[1024];
            size_t n = tok_string_decode(s, buf, sizeof(buf));
            tok_destroy(s);
            fwrite(buf, 1, n, out);
            continue;
        }
        srcpos_t at = pos_of(t);
        long v = 0;
        if (const_expr(p, at, "a PRINT operand", &v) != 0) {
            return -1;
        }
        fprintf(out, "%ld", v);
    } while (ps_accept(&p->ps, ','));
    return 0;
}

static int parse_print(parser_t *p, int newline)
{
    if (print_operands(p, stdout) != 0) {
        return -1;
    }
    if (newline) {
        fputc('\n', stdout);
    }
    fflush(stdout);
    return 0;
}

/* WARN "msg" / FAIL "msg" */
static int parse_diagnostic(parser_t *p, int fatal)
{
    srcpos_t at = pos_of(ps_peek(&p->ps));
    tok_t *msg = ps_expect_tok(&p->ps, TOK_STRING);
    if (msg == NULL) {
        p->nerrors++;
        return -1;
    }
    char buf[512];
    size_t n = tok_string_decode(msg, buf, sizeof(buf) - 1);
    buf[n] = '\0';
    tok_destroy(msg);

    if (fatal) {
        perror_pos(p, at, "%s", buf);
        return -1;
    }
    fprintf(stderr, "%s:%d:%d: warning: %s\n", at.file ? at.file : "<input>", at.line, at.col, buf);
    return 0;
}

/* ASSERT condition[, "message"] */
static int parse_assert(parser_t *p)
{
    srcpos_t at = pos_of(ps_peek(&p->ps));
    long v = 0;
    if (const_expr(p, at, "an ASSERT condition", &v) != 0) {
        return -1;
    }

    char msg[512];
    msg[0] = '\0';
    if (ps_accept(&p->ps, ',')) {
        tok_t *m = ps_expect_tok(&p->ps, TOK_STRING);
        if (m == NULL) {
            p->nerrors++;
            return -1;
        }
        size_t n = tok_string_decode(m, msg, sizeof(msg) - 1);
        msg[n] = '\0';
        tok_destroy(m);
    }

    if (v == 0) {
        perror_pos(p, at, "assertion failed%s%s", msg[0] != '\0' ? ": " : "", msg);
        return -1;
    }
    return 0;
}

/* ----------------------------------------------------------- macro layer */

/* Evaluate an expression that has to have a value right now. */
static int const_expr(parser_t *p, srcpos_t at, const char *what, long *out)
{
    expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
    if (e == NULL) {
        p->nerrors++;
        return -1;
    }
    expr_eval_t ev;
    expr_eval_init(&ev, p->st);
    ev.pc = image_pc(p->im);
    ev.pc_valid = 1;
    ev.label_addr = parse_time_label_addr;
    expr_status_t st = expr_eval(e, &ev, out);
    /* ev.undef_name points into the tree, so report before destroying it. */
    if (st != EXPR_OK) {
        if (st == EXPR_UNDEFINED) {
            perror_pos(p, at, "%s must be known here ('%s' is undefined)", what, ev.undef_name);
        } else if (st == EXPR_UNPLACED) {
            perror_pos(p, at,
                       "%s must be known here, but '%s' is in a section without a fixed "
                       "address",
                       what, ev.undef_name);
        } else {
            perror_pos(p, at, "%s must be known here: %s", what, expr_strerror(st));
        }
    }
    expr_destroy(e);
    return st == EXPR_OK ? 0 : -1;
}

/* The rest of the line as raw text, comment stripped. */
static void rest_of_line(const char *from, const char **start, size_t *len)
{
    const char *p = from;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    const char *end = p;
    int in_string = 0;
    while (*end != '\0' && *end != '\n') {
        if (*end == '"') {
            in_string = !in_string;
        } else if (*end == ';' && !in_string) {
            break;
        }
        end++;
    }
    while (end > p && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) {
        end--;
    }
    *start = p;
    *len = (size_t)(end - p);
}

/*
 * Split a macro argument list on commas that are not inside brackets or a
 * string. Arguments are raw text; rgbasm substitutes them before parsing.
 */
static int split_args(const char *text, size_t len, char **args, int max)
{
    int n = 0;
    size_t i = 0;

    while (i < len && n < max) {
        int depth = 0;
        int in_string = 0;
        size_t start = i;
        while (i < len) {
            char ch = text[i];
            if (ch == '"') {
                in_string = !in_string;
            } else if (!in_string) {
                if (ch == '[' || ch == '(') {
                    depth++;
                } else if (ch == ']' || ch == ')') {
                    depth--;
                } else if (ch == ',' && depth == 0) {
                    break;
                }
            }
            i++;
        }
        size_t s = start, e = i;
        while (s < e && (text[s] == ' ' || text[s] == '\t')) {
            s++;
        }
        while (e > s && (text[e - 1] == ' ' || text[e - 1] == '\t')) {
            e--;
        }
        args[n] = malloc(e - s + 1);
        if (args[n] == NULL) {
            return n;
        }
        memcpy(args[n], text + s, e - s);
        args[n][e - s] = '\0';
        n++;
        if (i < len) {
            i++; /* skip the comma */
        }
    }
    return n;
}

/* _NARG reflects the argument count of the invocation in progress. */
static void set_narg(parser_t *p, long n)
{
    sym_t *s = symtab_intern(p->st, "_NARG", 5);
    if (s != NULL) {
        s->kind = SYM_CONST;
        s->value = n;
        s->defined = 1;
        s->redefinable = 1;
    }
}

/* MACRO Name -- the body is captured once this line has been consumed. */
static int parse_macro_def(parser_t *p)
{
    tok_t *name = ps_next(&p->ps);
    if (name->type != TOK_IDENT) {
        perror_at(p, name, "expected a macro name after MACRO");
        tok_destroy(name);
        return -1;
    }
    free(p->pending_name);
    p->pending_name = malloc((size_t)name->len + 1);
    if (p->pending_name != NULL) {
        memcpy(p->pending_name, name->sval, (size_t)name->len);
        p->pending_name[name->len] = '\0';
        p->pending = PEND_MACRO_DEF;
    }
    tok_destroy(name);
    return p->pending_name != NULL ? 0 : -1;
}

/* A statement whose first word names a macro is an invocation. */
static int parse_macro_call(parser_t *p, sym_t *macro, const tok_t *name)
{
    const char *args_text;
    size_t args_len;
    rest_of_line(name->sval + name->len, &args_text, &args_len);

    char **args = calloc(PARSER_MAX_MACRO_ARGS, sizeof(*args));
    if (args == NULL) {
        return -1;
    }
    int nargs = args_len > 0 ? split_args(args_text, args_len, args, PARSER_MAX_MACRO_ARGS) : 0;

    /*
     * Leave the end-of-line for the statement loop: it consumes the
     * terminator and only then is it safe to push the macro body.
     */
    ps_skip_rest_of_line(&p->ps);

    p->pending = PEND_MACRO_CALL;
    p->pending_origin_line = name->line;
    p->pending_macro = macro;
    p->pending_args = args;
    p->pending_nargs = nargs;
    return 0;
}

/* REPT count */
static int parse_rept(parser_t *p)
{
    srcpos_t at = pos_of(ps_peek(&p->ps));
    long count = 0;
    if (const_expr(p, at, "a REPT count", &count) != 0) {
        return -1;
    }
    p->pending = PEND_REPT;
    p->pending_origin_line = at.line;
    p->pending_count = count;
    return 0;
}

/* FOR var, stop | FOR var, start, stop | FOR var, start, stop, step */
static int parse_for(parser_t *p)
{
    tok_t *var = ps_next(&p->ps);
    if (var->type != TOK_IDENT) {
        perror_at(p, var, "expected a variable name after FOR");
        tok_destroy(var);
        return -1;
    }
    srcpos_t at = pos_of(var);
    free(p->pending_name);
    p->pending_name = malloc((size_t)var->len + 1);
    if (p->pending_name == NULL) {
        tok_destroy(var);
        return -1;
    }
    memcpy(p->pending_name, var->sval, (size_t)var->len);
    p->pending_name[var->len] = '\0';
    tok_destroy(var);

    if (!ps_expect(&p->ps, ',')) {
        p->nerrors++;
        return -1;
    }

    long a = 0, b = 0, step = 1;
    if (const_expr(p, at, "a FOR bound", &a) != 0) {
        return -1;
    }
    long start = 0, stop = a;
    if (ps_accept(&p->ps, ',')) {
        if (const_expr(p, at, "a FOR bound", &b) != 0) {
            return -1;
        }
        start = a;
        stop = b;
        if (ps_accept(&p->ps, ',')) {
            if (const_expr(p, at, "a FOR step", &step) != 0) {
                return -1;
            }
        }
    }
    if (step == 0) {
        perror_pos(p, at, "a FOR step of 0 would never finish");
        return -1;
    }

    long count = (stop - start + (step > 0 ? step - 1 : step + 1)) / step;
    if (count < 0) {
        count = 0;
    }
    p->pending = PEND_FOR;
    p->pending_origin_line = at.line;
    p->pending_count = count;
    p->pending_start = start;
    p->pending_step = step;
    return 0;
}

/* SHIFT [n] -- drop the first n macro arguments. */
static int parse_shift(parser_t *p)
{
    long n = 1;
    if (ps_peek(&p->ps)->type != TOK_EOL && ps_peek(&p->ps)->type != TOK_EOF) {
        srcpos_t at = pos_of(ps_peek(&p->ps));
        if (const_expr(p, at, "a SHIFT count", &n) != 0) {
            return -1;
        }
    }
    ctx_t *m = NULL;
    for (ctx_t *c = p->lx->top; c != NULL; c = c->prev) {
        if (c->kind == CTX_MACRO) {
            m = c;
            break;
        }
    }
    if (m == NULL) {
        perror_at(p, ps_peek(&p->ps), "SHIFT is only meaningful inside a macro");
        return -1;
    }
    for (long i = 0; i < n && m->nargs > 0; ++i) {
        free(m->args[0]);
        memmove(m->args, m->args + 1, (size_t)(m->nargs - 1) * sizeof(*m->args));
        m->nargs--;
    }
    set_narg(p, m->nargs);
    return 0;
}

/* Perform whatever context switch the finished statement asked for. */
static void flush_pending(parser_t *p)
{
    pending_kind_t kind = p->pending;
    p->pending = PEND_NONE;

    switch (kind) {
        case PEND_NONE:
            break;

        case PEND_MACRO_DEF: {
            const char *body;
            size_t len;
            if (lexer_capture_block(p->lx, NULL, NULL, "endm", &body, &len) != 0) {
                fprintf(stderr, "error: macro '%s' has no ENDM\n", p->pending_name);
                p->nerrors++;
                break;
            }
            sym_t *s = symtab_intern(p->st, p->pending_name, (int)strlen(p->pending_name));
            if (s == NULL) {
                break;
            }
            if (s->defined) {
                fprintf(stderr, "error: '%s' is already defined\n", p->pending_name);
                p->nerrors++;
                break;
            }
            s->kind = SYM_MACRO;
            s->text = malloc(len + 1);
            if (s->text == NULL) {
                break;
            }
            memcpy(s->text, body, len);
            s->text[len] = '\0';
            s->text_len = len;
            s->defined = 1;
            break;
        }

        case PEND_MACRO_CALL: {
            sym_t *m = p->pending_macro;
            char **args = p->pending_args;
            int nargs = p->pending_nargs;
            p->pending_args = NULL;
            p->pending_nargs = 0;
            set_narg(p, nargs);
            const char *from_file = lexer_current_file(p->lx);
            int from_line = p->pending_origin_line;
            if (lexer_push_macro(p->lx, m->text, m->text_len, args, nargs, lexer_next_uniq(p->lx),
                                 m->name) != 0) {
                for (int i = 0; i < nargs; ++i) {
                    free(args[i]);
                }
                free(args);
                p->nerrors++;
            } else {
                lexer_set_origin(p->lx, from_file, from_line);
            }
            break;
        }

        case PEND_REPT: {
            const char *body;
            size_t len;
            if (lexer_capture_block(p->lx, "rept", "for", "endr", &body, &len) != 0) {
                fprintf(stderr, "error: REPT has no ENDR\n");
                p->nerrors++;
                break;
            }
            const char *rf = lexer_current_file(p->lx);
            int rl = p->pending_origin_line;
            lexer_push_rept(p->lx, body, len, (int)p->pending_count, rf);
            lexer_set_origin(p->lx, rf, rl);
            break;
        }

        case PEND_FOR: {
            const char *body;
            size_t len;
            if (lexer_capture_block(p->lx, "rept", "for", "endr", &body, &len) != 0) {
                fprintf(stderr, "error: FOR has no ENDR\n");
                p->nerrors++;
                break;
            }
            char *var = p->pending_name;
            p->pending_name = NULL;
            const char *ff = lexer_current_file(p->lx);
            int fl = p->pending_origin_line;
            lexer_push_for(p->lx, body, len, (int)p->pending_count, var, p->pending_start,
                           p->pending_step, ff);
            lexer_set_origin(p->lx, ff, fl);
            break;
        }

        case PEND_INCLUDE:
            break;
    }
}

/* ---------------------------------------------------- conditionals */

static int cond_active(const parser_t *p)
{
    return p->cond_depth == 0 || p->cond[p->cond_depth - 1].active;
}

/* True when the token opens, continues or closes a conditional. */
static int is_conditional(tok_type_t t)
{
    return t == TOK_KW_IF || t == TOK_KW_ELIF || t == TOK_KW_ELSE || t == TOK_KW_ENDC;
}

static int parse_conditional(parser_t *p, tok_t *kw)
{
    long v = 0;

    switch ((int)kw->type) {
        case TOK_KW_IF: {
            if (p->cond_depth >= PARSER_MAX_COND) {
                perror_at(p, kw, "conditionals nested too deeply");
                return -1;
            }
            int outer = cond_active(p);
            int taken = 0;
            if (outer) {
                srcpos_t at = pos_of(ps_peek(&p->ps));
                if (const_expr(p, at, "an IF condition", &v) != 0) {
                    v = 0;
                }
                taken = (v != 0);
            } else {
                ps_skip_rest_of_line(&p->ps);
            }
            p->cond[p->cond_depth].taken = taken;
            p->cond[p->cond_depth].active = outer && taken;
            p->cond_depth++;
            return 0;
        }

        case TOK_KW_ELIF: {
            if (p->cond_depth == 0) {
                perror_at(p, kw, "ELIF without IF");
                return -1;
            }
            cond_t *c = &p->cond[p->cond_depth - 1];
            int outer = p->cond_depth < 2 || p->cond[p->cond_depth - 2].active;
            if (outer && !c->taken) {
                srcpos_t at = pos_of(ps_peek(&p->ps));
                if (const_expr(p, at, "an ELIF condition", &v) != 0) {
                    v = 0;
                }
                c->active = (v != 0);
                c->taken = c->active;
            } else {
                ps_skip_rest_of_line(&p->ps);
                c->active = 0;
            }
            return 0;
        }

        case TOK_KW_ELSE: {
            if (p->cond_depth == 0) {
                perror_at(p, kw, "ELSE without IF");
                return -1;
            }
            cond_t *c = &p->cond[p->cond_depth - 1];
            int outer = p->cond_depth < 2 || p->cond[p->cond_depth - 2].active;
            c->active = outer && !c->taken;
            c->taken = 1;
            return 0;
        }

        case TOK_KW_ENDC:
            if (p->cond_depth == 0) {
                perror_at(p, kw, "ENDC without IF");
                return -1;
            }
            p->cond_depth--;
            return 0;

        default:
            break;
    }
    return -1;
}

/* --------------------------------------------------------------- sections */

/* Map a section-kind keyword to its enum, or -1. */
static int section_kind_of(tok_type_t t)
{
    switch ((int)t) {
        case TOK_KW_ROM0:
            return SECT_ROM0;
        case TOK_KW_ROMX:
            return SECT_ROMX;
        case TOK_KW_VRAM:
            return SECT_VRAM;
        case TOK_KW_SRAM:
            return SECT_SRAM;
        case TOK_KW_WRAM0:
            return SECT_WRAM0;
        case TOK_KW_WRAMX:
            return SECT_WRAMX;
        case TOK_KW_OAM:
            return SECT_OAM;
        case TOK_KW_HRAM:
            return SECT_HRAM;
        default:
            return -1;
    }
}

/* SECTION "name", KIND [ [addr] ] [, BANK[n]] */
static int parse_section(parser_t *p)
{
    tok_t *name = ps_expect_tok(&p->ps, TOK_STRING);
    if (name == NULL) {
        p->nerrors++;
        return -1;
    }
    char namebuf[128];
    size_t namelen = tok_string_decode(name, namebuf, sizeof(namebuf) - 1);
    namebuf[namelen] = '\0';
    srcpos_t at = pos_of(name);
    tok_destroy(name);

    if (!ps_expect(&p->ps, ',')) {
        p->nerrors++;
        return -1;
    }

    tok_t *kindtok = ps_next(&p->ps);
    int kind = section_kind_of(kindtok->type);
    if (kind < 0) {
        perror_at(p, kindtok, "expected a section kind such as ROM0 or WRAM0");
        tok_destroy(kindtok);
        return -1;
    }
    if (kind == SECT_ROMX) {
        perror_at(p, kindtok, "ROMX is not supported yet; only ROM0 fits a 32KB ROM");
        tok_destroy(kindtok);
        return -1;
    }
    tok_destroy(kindtok);

    /* An address in brackets pins the section; without one it floats. */
    long org = -1;
    if (ps_accept(&p->ps, '[')) {
        srcpos_t oat = pos_of(ps_peek(&p->ps));
        expr_t *e = expr_parse(&p->ps, p->lx, NULL);
        if (e == NULL) {
            p->nerrors++;
            return -1;
        }
        expr_eval_t ev;
        expr_eval_init(&ev, p->st);
        expr_status_t st = expr_eval(e, &ev, &org);
        expr_destroy(e);
        if (st != EXPR_OK) {
            perror_pos(p, oat, "a section address must be known here");
            return -1;
        }
        if (!ps_expect(&p->ps, ']')) {
            p->nerrors++;
            return -1;
        }
    }

    /* BANK[n] is accepted so long as it names bank 0. */
    int bank = 0;
    if (ps_accept(&p->ps, ',')) {
        if (!ps_accept(&p->ps, TOK_KW_BANK)) {
            perror_pos(p, at, "expected BANK after the section address");
            return -1;
        }
        if (!ps_expect(&p->ps, '[')) {
            p->nerrors++;
            return -1;
        }
        expr_t *e = expr_parse(&p->ps, p->lx, NULL);
        long v = 0;
        if (e == NULL) {
            p->nerrors++;
            return -1;
        }
        expr_eval_t ev;
        expr_eval_init(&ev, p->st);
        expr_status_t st = expr_eval(e, &ev, &v);
        expr_destroy(e);
        if (st != EXPR_OK || !ps_expect(&p->ps, ']')) {
            perror_pos(p, at, "a bank number must be known here");
            return -1;
        }
        if (v != 0) {
            perror_pos(p, at, "bank %ld is not supported yet; only bank 0 fits a 32KB ROM", v);
            return -1;
        }
        bank = (int)v;
    }

    if (image_new_section(p->im, namebuf, (int)namelen, (sect_kind_t)kind, bank, org, at.file,
                          at.line) == NULL) {
        perror_pos(p, at, "could not create section '%s'", namebuf);
        return -1;
    }
    /* Sections reset local-label scope, as they do in rgbasm. */
    free(p->cur_global);
    p->cur_global = NULL;
    return 0;
}

/* INCBIN "file"[, start[, length]] */
static int parse_incbin(parser_t *p)
{
    tok_t *name = ps_expect_tok(&p->ps, TOK_STRING);
    if (name == NULL) {
        p->nerrors++;
        return -1;
    }
    char path[512];
    size_t n = tok_string_decode(name, path, sizeof(path) - 1);
    path[n] = '\0';
    srcpos_t at = pos_of(name);
    const char *from = name->file;
    tok_destroy(name);

    source_t *src = source_load(p->ss, path, from);
    if (src == NULL) {
        perror_pos(p, at, "cannot open binary file '%s'", path);
        return -1;
    }

    long start = 0;
    long length = (long)src->len;
    if (ps_accept(&p->ps, ',')) {
        expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
        if (e == NULL) {
            p->nerrors++;
            return -1;
        }
        expr_eval_t ev;
        expr_eval_init(&ev, p->st);
        expr_status_t st = expr_eval(e, &ev, &start);
        expr_destroy(e);
        if (st != EXPR_OK) {
            perror_pos(p, at, "an INCBIN offset must be known here");
            return -1;
        }
        length = (long)src->len - start;
        if (ps_accept(&p->ps, ',')) {
            e = expr_parse(&p->ps, p->lx, p->cur_global);
            if (e == NULL) {
                p->nerrors++;
                return -1;
            }
            expr_eval_init(&ev, p->st);
            st = expr_eval(e, &ev, &length);
            expr_destroy(e);
            if (st != EXPR_OK) {
                perror_pos(p, at, "an INCBIN length must be known here");
                return -1;
            }
        }
    }

    if (start < 0 || length < 0 || (size_t)(start + length) > src->len) {
        perror_pos(p, at, "INCBIN range %ld+%ld is outside '%s' (%zu bytes)", start, length, path,
                   src->len);
        return -1;
    }
    return image_emit_bytes(p->im, (const uint8_t *)src->buf + start, (size_t)length);
}

/* -------------------------------------------------------------- operands */

static int is_reg_token(tok_type_t t)
{
    switch ((int)t) {
        case TOK_A:
        case TOK_B:
        case TOK_C:
        case TOK_D:
        case TOK_E:
        case TOK_H:
        case TOK_L:
        case TOK_AF:
        case TOK_BC:
        case TOK_DE:
        case TOK_HL:
        case TOK_SP:
            return 1;
        default:
            return 0;
    }
}

/* Inside brackets: a register form such as [hl+], or an address expression. */
static int parse_mem_operand(parser_t *p, operand_t *o)
{
    tok_t *t = ps_peek(&p->ps);
    tok_type_t tt = t->type;

    if (tt == TOK_BC || tt == TOK_DE || tt == TOK_HL || tt == TOK_HLI || tt == TOK_HLD ||
        tt == TOK_C) {
        tok_t *nx = ps_peek2(&p->ps);
        int plus_minus = (tt == TOK_HL) && (nx->type == '+' || nx->type == '-');
        if (nx->type == ']' || plus_minus) {
            tok_destroy(ps_next(&p->ps));
            if (plus_minus) {
                tok_t *sign = ps_next(&p->ps);
                tt = (sign->type == '+') ? TOK_HLI : TOK_HLD;
                tok_destroy(sign);
            }
            o->kind = A_MEM_REG;
            o->tok = tt;
            return ps_expect(&p->ps, ']') ? 0 : -1;
        }
    }

    o->kind = A_MEM_EXPR;
    o->expr = expr_parse(&p->ps, p->lx, p->cur_global);
    if (o->expr == NULL) {
        p->nerrors++;
        return -1;
    }
    return ps_expect(&p->ps, ']') ? 0 : -1;
}

static int parse_operand(parser_t *p, operand_t *o)
{
    tok_t *t = ps_peek(&p->ps);

    memset(o, 0, sizeof(*o));
    o->file = t->file;
    o->line = t->line;
    o->col = t->col;

    if (t->type == '[') {
        tok_destroy(ps_next(&p->ps));
        return parse_mem_operand(p, o);
    }

    if (t->type == TOK_SP) {
        /* `sp + n` is the ld hl,sp+e8 form; bare `sp` is the register. */
        tok_t *nx = ps_peek2(&p->ps);
        if (nx->type == '+' || nx->type == '-') {
            int negate = (nx->type == '-');
            tok_destroy(ps_next(&p->ps)); /* sp */
            tok_destroy(ps_next(&p->ps)); /* + or - */
            o->kind = A_SP_EXPR;
            o->expr = expr_parse(&p->ps, p->lx, p->cur_global);
            if (o->expr == NULL) {
                p->nerrors++;
                return -1;
            }
            if (negate) {
                expr_t *neg = calloc(1, sizeof(*neg));
                if (neg == NULL) {
                    return -1;
                }
                neg->kind = EX_UNARY;
                neg->op = '-';
                neg->lhs = o->expr;
                neg->file = o->file;
                neg->line = o->line;
                neg->col = o->col;
                o->expr = neg;
            }
            return 0;
        }
    }

    if (is_reg_token(t->type)) {
        o->kind = A_REG;
        o->tok = t->type;
        tok_destroy(ps_next(&p->ps));
        return 0;
    }

    if (t->type == TOK_NZ || t->type == TOK_Z || t->type == TOK_NC) {
        o->kind = A_COND;
        o->tok = t->type;
        tok_destroy(ps_next(&p->ps));
        return 0;
    }

    o->kind = A_EXPR;
    o->expr = expr_parse(&p->ps, p->lx, p->cur_global);
    if (o->expr == NULL) {
        p->nerrors++;
        return -1;
    }
    return 0;
}

static int parse_instruction(parser_t *p, tok_t *mnem)
{
    operand_t ops[2];
    int nops = 0;
    int ret = 0;

    memset(ops, 0, sizeof(ops));

    tok_t *t = ps_peek(&p->ps);
    if (t->type != TOK_EOL && t->type != TOK_EOF) {
        do {
            if (nops == 2) {
                perror_at(p, ps_peek(&p->ps), "too many operands");
                ret = -1;
                goto done;
            }
            if (parse_operand(p, &ops[nops]) != 0) {
                ret = -1;
                goto done;
            }
            nops++;
        } while (ps_accept(&p->ps, ','));
    }

    if (optab_encode(p->im, p->lx, mnem, ops, nops) != 0) {
        p->nerrors++;
        return -1;
    }
    return 0;

done:
    for (int i = 0; i < nops; ++i) {
        expr_destroy(ops[i].expr);
    }
    return ret;
}

/* ------------------------------------------------------------ directives */

static int parse_include(parser_t *p)
{
    tok_t *name = ps_expect_tok(&p->ps, TOK_STRING);
    if (name == NULL) {
        p->nerrors++;
        return -1;
    }
    char path[512];
    size_t n = tok_string_decode(name, path, sizeof(path) - 1);
    path[n] = '\0';

    free(p->pending_include);
    p->pending_include = strdup(path);
    p->pending_include_from = name->file;
    p->pending_include_line = name->line;
    tok_destroy(name);
    return p->pending_include != NULL ? 0 : -1;
}

/* Push a deferred INCLUDE, once the including statement has been consumed. */
static void flush_pending_include(parser_t *p)
{
    if (p->pending_include == NULL) {
        return;
    }
    char *path = p->pending_include;
    p->pending_include = NULL;

    if (lexer_push_file(p->lx, path, p->pending_include_from, p->pending_include_line) != 0) {
        tok_t t;
        memset(&t, 0, sizeof(t));
        t.type = TOK_STRING;
        t.sval = "";
        t.file = p->pending_include_from;
        lexer_error_at(p->lx, &t, "cannot open included file '%s'", path);
        p->nerrors++;
    }
    free(path);
}

/* EXPORT/GLOBAL name[, name...] -- accepted; meaningful once there is a linker */
static int parse_export(parser_t *p)
{
    do {
        tok_t *t = ps_next(&p->ps);
        if (t->type != TOK_IDENT && t->type != TOK_LOCAL) {
            perror_at(p, t, "expected a symbol name");
            tok_destroy(t);
            return -1;
        }
        char *full = qualify(p, t);
        tok_destroy(t);
        if (full == NULL) {
            return -1;
        }
        sym_t *s = symtab_intern(p->st, full, (int)strlen(full));
        free(full);
        if (s != NULL) {
            s->exported = 1;
        }
    } while (ps_accept(&p->ps, ','));
    return 0;
}

static int parse_directive(parser_t *p, tok_t *kw)
{
    switch ((int)kw->type) {
        case TOK_KW_DB:
            return parse_data(p, 1);
        case TOK_KW_DW:
            return parse_data(p, 2);
        case TOK_KW_DL:
            return parse_data(p, 4);
        case TOK_KW_DS:
            return parse_ds(p);
        case TOK_KW_INCLUDE:
            return parse_include(p);
        case TOK_KW_INCBIN:
            return parse_incbin(p);
        case TOK_KW_SECTION:
            return parse_section(p);
        case TOK_KW_MACRO:
            return parse_macro_def(p);
        case TOK_KW_REPT:
            return parse_rept(p);
        case TOK_KW_FOR:
            return parse_for(p);
        case TOK_KW_SHIFT:
            return parse_shift(p);
        case TOK_KW_PRINT:
            return parse_print(p, 0);
        case TOK_KW_PRINTLN:
            return parse_print(p, 1);
        case TOK_KW_WARN:
            return parse_diagnostic(p, 0);
        case TOK_KW_FAIL:
            return parse_diagnostic(p, 1);
        case TOK_KW_ASSERT:
            return parse_assert(p);
        case TOK_KW_ENDM:
            perror_at(p, kw, "ENDM without MACRO");
            return -1;
        case TOK_KW_ENDR:
            perror_at(p, kw, "ENDR without REPT or FOR");
            return -1;
        case TOK_KW_EXPORT:
        case TOK_KW_GLOBAL:
            return parse_export(p);
        case TOK_KW_DEF:
        case TOK_KW_REDEF: {
            int allow_redef = (kw->type == TOK_KW_REDEF);
            tok_t *name = ps_next(&p->ps);
            if (name->type != TOK_IDENT && name->type != TOK_LOCAL) {
                perror_at(p, name, "expected a symbol name after %s",
                          allow_redef ? "REDEF" : "DEF");
                tok_destroy(name);
                return -1;
            }
            tok_t *how = ps_next(&p->ps);
            if (how->type != TOK_KW_EQU && how->type != '=' && how->type != TOK_SET &&
                how->type != TOK_KW_EQUS) {
                perror_at(p, how, "expected EQU, EQUS or '=' after the symbol name");
                tok_destroy(name);
                tok_destroy(how);
                return -1;
            }
            tok_type_t how_type = how->type;
            tok_destroy(how);
            int r = parse_symbol_def(p, name, how_type, allow_redef);
            tok_destroy(name);
            return r;
        }
        default:
            break;
    }
    perror_at(p, kw, "directive is not supported yet");
    return -1;
}

static int is_directive(tok_type_t t)
{
    switch ((int)t) {
        case TOK_KW_DB:
        case TOK_KW_DW:
        case TOK_KW_DL:
        case TOK_KW_DS:
        case TOK_KW_INCLUDE:
        case TOK_KW_INCBIN:
        case TOK_KW_SECTION:
        case TOK_KW_MACRO:
        case TOK_KW_REPT:
        case TOK_KW_FOR:
        case TOK_KW_SHIFT:
        case TOK_KW_PRINT:
        case TOK_KW_PRINTLN:
        case TOK_KW_WARN:
        case TOK_KW_FAIL:
        case TOK_KW_ASSERT:
        case TOK_KW_ENDM:
        case TOK_KW_ENDR:
        case TOK_KW_EXPORT:
        case TOK_KW_GLOBAL:
        case TOK_KW_DEF:
        case TOK_KW_REDEF:
            return 1;
        default:
            return 0;
    }
}

/* ------------------------------------------------------------- statements */

static int parse_statement(parser_t *p)
{
    tok_t *t = ps_peek(&p->ps);

    /* A label definition may be followed by more of the statement. */
    if (t->type == TOK_IDENT || t->type == TOK_LOCAL) {
        tok_t *nx = ps_peek2(&p->ps);

        if (nx->type == ':') {
            tok_t *name = ps_next(&p->ps);
            tok_destroy(ps_next(&p->ps));          /* ':' */
            int exported = ps_accept(&p->ps, ':'); /* '::' exports */
            int r = define_label(p, name, exported);
            tok_destroy(name);
            if (r != 0) {
                return -1;
            }
            t = ps_peek(&p->ps);
        } else if (nx->type == TOK_KW_EQU || nx->type == '=' || nx->type == TOK_SET ||
                   nx->type == TOK_KW_EQUS) {
            tok_t *name = ps_next(&p->ps);
            tok_t *how = ps_next(&p->ps);
            tok_type_t how_type = how->type;
            tok_destroy(how);
            int r = parse_symbol_def(p, name, how_type, 0);
            tok_destroy(name);
            return r;
        } else if (t->type == TOK_LOCAL && (nx->type == TOK_EOL || nx->type == TOK_EOF)) {
            /* A local label on a line of its own needs no colon. */
            tok_t *name = ps_next(&p->ps);
            int r = define_label(p, name, 0);
            tok_destroy(name);
            return r;
        } else if (t->type == TOK_IDENT) {
            /*
             * An identifier that names a macro invokes it. Nothing else can
             * start a statement with a bare identifier, so this is checked
             * after labels and constant definitions.
             */
            char namebuf[128];
            int nlen = t->len < (int)sizeof(namebuf) - 1 ? t->len : (int)sizeof(namebuf) - 1;
            memcpy(namebuf, t->sval, (size_t)nlen);
            namebuf[nlen] = '\0';
            sym_t *sym = symtab_lookup(p->st, namebuf, nlen);
            if (sym != NULL && sym->defined && sym->kind == SYM_MACRO) {
                tok_t *name = ps_next(&p->ps);
                int r = parse_macro_call(p, sym, name);
                tok_destroy(name);
                return r;
            }
        }
    }

    if (t->type == TOK_EOL || t->type == TOK_EOF) {
        return 0;
    }

    if (is_conditional(t->type)) {
        tok_t *kw = ps_next(&p->ps);
        int r = parse_conditional(p, kw);
        tok_destroy(kw);
        return r;
    }

    if (is_directive(t->type)) {
        tok_t *kw = ps_next(&p->ps);
        int r = parse_directive(p, kw);
        tok_destroy(kw);
        return r;
    }

    if (optab_is_mnemonic(t->type)) {
        tok_t *mnem = ps_next(&p->ps);
        int r = parse_instruction(p, mnem);
        tok_destroy(mnem);
        return r;
    }

    {
        char got[64];
        tok_type_str(t->type, got, sizeof(got));
        perror_at(p, t, "expected an instruction, directive or label, found %s", got);
    }
    return -1;
}

int parser_run(parser_t *p)
{
    for (;;) {
        tok_t *t = ps_peek(&p->ps);
        if (t->type == TOK_EOF) {
            break;
        }
        if (t->type == TOK_EOL) {
            tok_destroy(ps_next(&p->ps));
            continue;
        }

        /*
         * Inside a false branch only the conditional directives themselves
         * are honoured; everything else is discarded a line at a time.
         */
        if (!cond_active(p)) {
            if (is_conditional(t->type)) {
                tok_t *kw = ps_next(&p->ps);
                parse_conditional(p, kw);
                tok_destroy(kw);
            }
            ps_skip_to_eol(&p->ps);
            continue;
        }

        if (parse_statement(p) != 0) {
            if (p->nerrors >= PARSER_MAX_ERRORS) {
                fprintf(stderr, "too many errors, stopping\n");
                break;
            }
            ps_skip_to_eol(&p->ps);
            p->pending = PEND_NONE;
            flush_pending_include(p);
            continue;
        }

        /* A statement must end at the end of its line. */
        t = ps_peek(&p->ps);
        if (t->type == TOK_EOL) {
            tok_destroy(ps_next(&p->ps));
        } else if (t->type != TOK_EOF) {
            char got[64];
            tok_type_str(t->type, got, sizeof(got));
            perror_at(p, t, "unexpected %s after the end of the statement", got);
            ps_skip_to_eol(&p->ps);
        }

        /*
         * Only now, with the statement complete and no tokens buffered, is it
         * safe to switch the lexer to a different source.
         */
        flush_pending(p);
        flush_pending_include(p);
    }
    if (p->cond_depth > 0) {
        fprintf(stderr, "error: %d unterminated IF (missing ENDC)\n", p->cond_depth);
        p->nerrors++;
    }
    return p->nerrors;
}
