#include <string.h>
#include "as/expr.h"
#include "as/lexer.h"
#include "as/pstream.h"
#include "as/source.h"
#include "as/symtab.h"
#include "ut.h"

void expr_test(void);

/* ------------------------------------------------------------- fixture */

typedef struct {
    source_set_t *ss;
    lexer_t lx;
    pstream_t ps;
    symtab_t *st;
    expr_t *e;
} exprfix_t;

static int fix_init(exprfix_t *f, const char *src)
{
    f->e = NULL;
    f->ss = source_set_create();
    ASSERT(f->ss != NULL);
    f->st = symtab_create();
    ASSERT(f->st != NULL);
    source_t *s = source_add_string(f->ss, "expr.asm", src, strlen(src));
    ASSERT(s != NULL);
    lexer_init(&f->lx, f->ss);
    ASSERT(lexer_push_source(&f->lx, s) == 0);
    ps_init(&f->ps, &f->lx);
    return 0;
}

static void fix_free(exprfix_t *f)
{
    expr_destroy(f->e);
    ps_finish(&f->ps);
    lexer_finish(&f->lx);
    symtab_destroy(f->st);
    source_set_destroy(f->ss);
}

static int def_const(exprfix_t *f, const char *name, long value)
{
    sym_t *s = symtab_intern(f->st, name, (int)strlen(name));
    ASSERT(s != NULL);
    s->kind = SYM_CONST;
    s->value = value;
    s->defined = 1;
    return 0;
}

static int def_label(exprfix_t *f, const char *name, long addr)
{
    sym_t *s = symtab_intern(f->st, name, (int)strlen(name));
    ASSERT(s != NULL);
    s->kind = SYM_LABEL;
    s->sect = NULL;
    s->offset = addr;
    s->defined = 1;
    return 0;
}

/* Parse `src` as an expression and assert it evaluates to `expected`. */
static int eval_is(const char *src, long expected)
{
    exprfix_t f;
    ASSERT(fix_init(&f, src) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    if (f.e == NULL) {
        printf("    \"%s\": parse failed\n", src);
        fix_free(&f);
        return -1;
    }
    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    expr_status_t st = expr_eval(f.e, &ev, &got);
    if (st != EXPR_OK) {
        printf("    \"%s\": eval failed: %s\n", src, expr_strerror(st));
        fix_free(&f);
        return -1;
    }
    if (got != expected) {
        printf("    \"%s\": expected %ld, got %ld\n", src, expected, got);
        fix_free(&f);
        return -1;
    }
    fix_free(&f);
    return 0;
}

/* Assert that parsing `src` fails with a syntax error. */
static int parse_fails(const char *src)
{
    exprfix_t f;
    ASSERT(fix_init(&f, src) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    int failed = (f.e == NULL);
    fix_free(&f);
    if (!failed) {
        printf("    \"%s\": expected a parse error\n", src);
        return -1;
    }
    return 0;
}

/* Assert that evaluating `src` returns `want`. */
static int eval_status(const char *src, expr_status_t want)
{
    exprfix_t f;
    ASSERT(fix_init(&f, src) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);
    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    expr_status_t st = expr_eval(f.e, &ev, &got);
    fix_free(&f);
    ASSERT(st == want);
    return 0;
}

/* --------------------------------------------------------------- tests */

static int literal_test(void)
{
    ASSERT(eval_is("42", 42) == 0);
    ASSERT(eval_is("$FF", 255) == 0);
    ASSERT(eval_is("0xff", 255) == 0);
    ASSERT(eval_is("%1010", 10) == 0);
    ASSERT(eval_is("0b1010", 10) == 0);
    ASSERT(eval_is("&17", 15) == 0);
    ASSERT(eval_is("'A'", 65) == 0);
    ASSERT(eval_is("1_000", 1000) == 0);
    return 0;
}

static int precedence_test(void)
{
    ASSERT(eval_is("1 + 2 * 3", 7) == 0);
    ASSERT(eval_is("(1 + 2) * 3", 9) == 0);
    ASSERT(eval_is("2 * 3 + 1", 7) == 0);
    ASSERT(eval_is("1 | 2 & 2", 3) == 0);
    ASSERT(eval_is("1 << 2 + 1", 8) == 0);
    ASSERT(eval_is("1 + 2 == 3", 1) == 0);
    ASSERT(eval_is("0 || 1 && 0", 0) == 0);
    ASSERT(eval_is("1 ^ 3 & 1", 0) == 0);
    return 0;
}

static int associativity_test(void)
{
    /* Every binary level is left-associative. */
    ASSERT(eval_is("10 - 3 - 2", 5) == 0);
    ASSERT(eval_is("100 / 5 / 2", 10) == 0);
    ASSERT(eval_is("16 >> 1 >> 2", 2) == 0);
    ASSERT(eval_is("1 - 2 + 3", 2) == 0);
    return 0;
}

static int arithmetic_test(void)
{
    ASSERT(eval_is("7 / 2", 3) == 0);
    ASSERT(eval_is("7 % 3", 1) == 0);
    ASSERT(eval_is("$FF & $0F", 0x0f) == 0);
    ASSERT(eval_is("$F0 | $0F", 0xff) == 0);
    ASSERT(eval_is("$FF ^ $0F", 0xf0) == 0);
    ASSERT(eval_is("1 << 8", 256) == 0);
    ASSERT(eval_is("$100 >> 4", 16) == 0);
    return 0;
}

static int comparison_test(void)
{
    ASSERT(eval_is("1 < 2", 1) == 0);
    ASSERT(eval_is("2 < 1", 0) == 0);
    ASSERT(eval_is("2 >= 2", 1) == 0);
    ASSERT(eval_is("2 <= 1", 0) == 0);
    ASSERT(eval_is("3 == 3", 1) == 0);
    ASSERT(eval_is("3 != 3", 0) == 0);
    ASSERT(eval_is("1 && 1", 1) == 0);
    ASSERT(eval_is("0 || 0", 0) == 0);
    return 0;
}

static int unary_test(void)
{
    ASSERT(eval_is("-5", -5) == 0);
    ASSERT(eval_is("+5", 5) == 0);
    ASSERT(eval_is("~0", -1) == 0);
    ASSERT(eval_is("!0", 1) == 0);
    ASSERT(eval_is("!5", 0) == 0);
    ASSERT(eval_is("- -5", 5) == 0);
    ASSERT(eval_is("3 * -2", -6) == 0);
    return 0;
}

static int builtin_test(void)
{
    ASSERT(eval_is("HIGH($1234)", 0x12) == 0);
    ASSERT(eval_is("LOW($1234)", 0x34) == 0);
    ASSERT(eval_is("high($ABCD)", 0xab) == 0);
    ASSERT(eval_is("LOW($1234 + 1)", 0x35) == 0);
    return 0;
}

static int symbol_test(void)
{
    exprfix_t f;
    ASSERT(fix_init(&f, "Base + 4") == 0);
    ASSERT(def_const(&f, "Base", 0x100) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);
    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_OK);
    ASSERT(got == 0x104);
    fix_free(&f);

    /* Symbol names are case-sensitive. */
    ASSERT(fix_init(&f, "base") == 0);
    ASSERT(def_const(&f, "Base", 1) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);
    expr_eval_init(&ev, f.st);
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_UNDEFINED);
    fix_free(&f);
    return 0;
}

static int forward_reference_test(void)
{
    /*
     * The whole point of keeping a tree: parse a reference to a label that
     * does not exist yet, define it, then evaluate.
     */
    exprfix_t f;
    ASSERT(fix_init(&f, "Later + 2") == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);

    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_UNDEFINED);
    ASSERT(strcmp(ev.undef_name, "Later") == 0);

    ASSERT(def_label(&f, "Later", 0x150) == 0);
    expr_eval_init(&ev, f.st);
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_OK);
    ASSERT(got == 0x152);
    fix_free(&f);
    return 0;
}

static int def_test(void)
{
    exprfix_t f;
    ASSERT(fix_init(&f, "DEF(Present)") == 0);
    ASSERT(def_const(&f, "Present", 7) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);
    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_OK);
    ASSERT(got == 1);
    fix_free(&f);

    /* DEF() of an unknown symbol is 0, not an error. */
    ASSERT(eval_is("DEF(Missing)", 0) == 0);
    return 0;
}

static int bank_test(void)
{
    exprfix_t f;
    ASSERT(fix_init(&f, "BANK(Code)") == 0);
    ASSERT(def_label(&f, "Code", 0x150) == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);
    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = -1;
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_OK);
    ASSERT(got == 0); /* ROM0 only, for now */
    fix_free(&f);
    return 0;
}

static int pc_test(void)
{
    exprfix_t f;
    ASSERT(fix_init(&f, "$150 - @") == 0);
    f.e = expr_parse(&f.ps, &f.lx, NULL);
    ASSERT(f.e != NULL);

    expr_eval_t ev;
    expr_eval_init(&ev, f.st);
    long got = 0;
    /* @ is meaningless outside a section. */
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_UNSUPPORTED);

    expr_eval_init(&ev, f.st);
    ev.pc = 0x104;
    ev.pc_valid = 1;
    ASSERT(expr_eval(f.e, &ev, &got) == EXPR_OK);
    ASSERT(got == 0x4c);
    fix_free(&f);
    return 0;
}

static int error_test(void)
{
    ASSERT(eval_status("1 / 0", EXPR_DIV_ZERO) == 0);
    ASSERT(eval_status("1 % 0", EXPR_DIV_ZERO) == 0);
    ASSERT(eval_status("Nope", EXPR_UNDEFINED) == 0);
    ASSERT(eval_status("Nope + 1", EXPR_UNDEFINED) == 0);
    return 0;
}

static int syntax_error_test(void)
{
    ASSERT(parse_fails("1 +") == 0);
    ASSERT(parse_fails("(1") == 0);
    ASSERT(parse_fails("*") == 0);
    ASSERT(parse_fails("HIGH 5") == 0);
    ASSERT(parse_fails("DEF(1)") == 0);
    ASSERT(parse_fails("") == 0);
    return 0;
}

void expr_test(void)
{
    ut_run(literal_test);
    ut_run(precedence_test);
    ut_run(associativity_test);
    ut_run(arithmetic_test);
    ut_run(comparison_test);
    ut_run(unary_test);
    ut_run(builtin_test);
    ut_run(symbol_test);
    ut_run(forward_reference_test);
    ut_run(def_test);
    ut_run(bank_test);
    ut_run(pc_test);
    ut_run(error_test);
    ut_run(syntax_error_test);
}
