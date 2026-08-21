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
    p->nerrors = 0;
    ps_init(&p->ps, lx);
}

void parser_finish(parser_t *p)
{
    ps_finish(&p->ps);
    free(p->cur_global);
    free(p->pending_include);
    p->cur_global = NULL;
    p->pending_include = NULL;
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
static int parse_symbol_def(parser_t *p, const tok_t *name, tok_type_t how, int allow_redef)
{
    expr_t *e = expr_parse(&p->ps, p->lx, p->cur_global);
    if (e == NULL) {
        p->nerrors++;
        return -1;
    }

    expr_eval_t ev;
    expr_eval_init(&ev, p->st);
    long v = 0;
    expr_status_t st = expr_eval(e, &ev, &v);
    expr_destroy(e);
    if (st != EXPR_OK) {
        if (st == EXPR_UNDEFINED) {
            perror_at(p, name, "undefined symbol '%s' in constant definition", ev.undef_name);
        } else {
            perror_at(p, name, "%s", expr_strerror(st));
        }
        return -1;
    }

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
    if (width == 1) {
        return image_emit_patch(p->im, PATCH_U8, e, off, at.file, at.line, at.col);
    }
    return image_emit_patch(p->im, PATCH_U16, e, off, at.file, at.line, at.col);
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

    if (lexer_push_file(p->lx, path, p->pending_include_from) != 0) {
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
            if (how->type != TOK_KW_EQU && how->type != '=' && how->type != TOK_SET) {
                perror_at(p, how, "expected EQU or '=' after the symbol name");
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
        } else if (nx->type == TOK_KW_EQU || nx->type == '=' || nx->type == TOK_SET) {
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
        }
    }

    if (t->type == TOK_EOL || t->type == TOK_EOF) {
        return 0;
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

        if (parse_statement(p) != 0) {
            if (p->nerrors >= PARSER_MAX_ERRORS) {
                fprintf(stderr, "too many errors, stopping\n");
                break;
            }
            ps_skip_to_eol(&p->ps);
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

        /* Only now is it safe to switch to a different source. */
        flush_pending_include(p);
    }
    return p->nerrors;
}
