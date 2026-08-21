#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "as/lexer.h"
#include "as/source.h"
#include "as/tok.h"
#include "ut.h"

void lex_test(void);

/* ------------------------------------------------------------- fixture */

typedef struct {
    source_set_t *ss;
    lexer_t l;
} lexfix_t;

static int lexfix_init(lexfix_t *f, const char *src)
{
    f->ss = source_set_create();
    ASSERT(f->ss != NULL);
    source_t *s = source_add_string(f->ss, "test.asm", src, strlen(src));
    ASSERT(s != NULL);
    lexer_init(&f->l, f->ss);
    ASSERT(lexer_push_source(&f->l, s) == 0);
    return 0;
}

static void lexfix_free(lexfix_t *f)
{
    lexer_finish(&f->l);
    source_set_destroy(f->ss);
}

/* Assert the next token's type. */
static int check(lexfix_t *f, tok_type_t type)
{
    tok_t *t = lexer_next(&f->l);
    ASSERT(t != NULL);
    if (t->type != type) {
        char want[64], got[64];
        printf("    expected %s, got %s ('%.*s') at %d:%d\n",
               tok_type_str(type, want, sizeof(want)), tok_type_str(t->type, got, sizeof(got)),
               t->len, t->sval, t->line, t->col);
        tok_destroy(t);
        return -1;
    }
    tok_destroy(t);
    return 0;
}

/* Assert the next token's type and exact text. */
static int check_str(lexfix_t *f, tok_type_t type, const char *s)
{
    tok_t *t = lexer_next(&f->l);
    ASSERT(t != NULL);
    ASSERT(t->type == type);
    if (!tok_is(t, s)) {
        printf("    expected text \"%s\", got \"%.*s\"\n", s, t->len, t->sval);
        tok_destroy(t);
        return -1;
    }
    tok_destroy(t);
    return 0;
}

/* Assert the next token is a number with the given decoded value. */
static int check_num(lexfix_t *f, long expected)
{
    tok_t *t = lexer_next(&f->l);
    ASSERT(t != NULL);
    if (t->type != TOK_NUM || t->ival != expected) {
        printf("    expected number %ld, got type %d value %ld ('%.*s')\n", expected, (int)t->type,
               t->ival, t->len, t->sval);
        tok_destroy(t);
        return -1;
    }
    tok_destroy(t);
    return 0;
}

/* Assert the next token is a string decoding to `expected`. */
static int check_string(lexfix_t *f, const char *expected)
{
    tok_t *t = lexer_next(&f->l);
    ASSERT(t != NULL);
    ASSERT(t->type == TOK_STRING);
    char buf[256];
    size_t n = tok_string_decode(t, buf, sizeof(buf));
    tok_destroy(t);
    ASSERT(n == strlen(expected));
    ASSERT(memcmp(buf, expected, n) == 0);
    return 0;
}

/* --------------------------------------------------------------- tests */

static int keyword_table_test(void)
{
    /* The table must be sorted, or bsearch silently misses entries. */
    size_t n = tok_keyword_count();
    ASSERT(n > 0);
    for (size_t i = 1; i < n; ++i) {
        const char *prev = tok_keyword_name(i - 1, NULL);
        const char *cur = tok_keyword_name(i, NULL);
        if (strcmp(prev, cur) >= 0) {
            printf("    keyword table unsorted at %zu: \"%s\" >= \"%s\"\n", i, prev, cur);
            return -1;
        }
    }
    /* Every entry must be reachable, in any case. */
    for (size_t i = 0; i < n; ++i) {
        tok_type_t want;
        const char *name = tok_keyword_name(i, &want);
        int len = (int)strlen(name);
        if (tok_keyword(name, len) != want) {
            printf("    keyword \"%s\" not reachable\n", name);
            return -1;
        }
        char upper[32];
        for (int j = 0; j < len; ++j) {
            upper[j] = (char)toupper((unsigned char)name[j]);
        }
        if (tok_keyword(upper, len) != want) {
            printf("    keyword \"%s\" not reachable in upper case\n", name);
            return -1;
        }
    }
    return 0;
}

static int basic_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "ld a, [hl]\n") == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_A) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, '[') == 0);
    ASSERT(check(&f, TOK_HL) == 0);
    ASSERT(check(&f, ']') == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    lexfix_free(&f);
    return 0;
}

static int case_test(void)
{
    /* Keywords are case-insensitive. */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "LD A, [HL]\nLd a, [Hl]\n") == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_A) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, '[') == 0);
    ASSERT(check(&f, TOK_HL) == 0);
    ASSERT(check(&f, ']') == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_A) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, '[') == 0);
    ASSERT(check(&f, TOK_HL) == 0);
    ASSERT(check(&f, ']') == 0);
    lexfix_free(&f);

    /* Symbols are case-sensitive and keep their exact spelling. */
    ASSERT(lexfix_init(&f, "Foo foo FOO") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "Foo") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "foo") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "FOO") == 0);
    lexfix_free(&f);
    return 0;
}

static int ident_test(void)
{
    /* A keyword prefix must not swallow a longer identifier. */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "ldx a1 hlx section_name .loop") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "ldx") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "a1") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "hlx") == 0);
    ASSERT(check_str(&f, TOK_IDENT, "section_name") == 0);
    ASSERT(check_str(&f, TOK_LOCAL, ".loop") == 0);
    lexfix_free(&f);
    return 0;
}

static int number_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "$FF $ff 0xFF 0Xff %1010 0b1010 &17 42 0 1_000 'a' '\\n' '\\\\'") == 0);
    ASSERT(check_num(&f, 0xff) == 0);
    ASSERT(check_num(&f, 0xff) == 0);
    ASSERT(check_num(&f, 0xff) == 0);
    ASSERT(check_num(&f, 0xff) == 0);
    ASSERT(check_num(&f, 10) == 0);
    ASSERT(check_num(&f, 10) == 0);
    ASSERT(check_num(&f, 017) == 0);
    ASSERT(check_num(&f, 42) == 0);
    ASSERT(check_num(&f, 0) == 0);
    ASSERT(check_num(&f, 1000) == 0);
    ASSERT(check_num(&f, 'a') == 0);
    ASSERT(check_num(&f, '\n') == 0);
    ASSERT(check_num(&f, '\\') == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_EOF) == 0);
    lexfix_free(&f);
    return 0;
}

static int operator_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "<< >> == != <= >= && || + - * / ~ ^ ( ) [ ] , : < > = ! & |") == 0);
    ASSERT(check(&f, TOK_SHL) == 0);
    ASSERT(check(&f, TOK_SHR) == 0);
    ASSERT(check(&f, TOK_EQ) == 0);
    ASSERT(check(&f, TOK_NE) == 0);
    ASSERT(check(&f, TOK_LE) == 0);
    ASSERT(check(&f, TOK_GE) == 0);
    ASSERT(check(&f, TOK_LOGAND) == 0);
    ASSERT(check(&f, TOK_LOGOR) == 0);
    ASSERT(check(&f, '+') == 0);
    ASSERT(check(&f, '-') == 0);
    ASSERT(check(&f, '*') == 0);
    ASSERT(check(&f, '/') == 0);
    ASSERT(check(&f, '~') == 0);
    ASSERT(check(&f, '^') == 0);
    ASSERT(check(&f, '(') == 0);
    ASSERT(check(&f, ')') == 0);
    ASSERT(check(&f, '[') == 0);
    ASSERT(check(&f, ']') == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, ':') == 0);
    ASSERT(check(&f, '<') == 0);
    ASSERT(check(&f, '>') == 0);
    ASSERT(check(&f, '=') == 0);
    ASSERT(check(&f, '!') == 0);
    ASSERT(check(&f, '&') == 0);
    ASSERT(check(&f, '|') == 0);
    lexfix_free(&f);

    /* '%' and '&' are literal prefixes only when a digit follows immediately. */
    ASSERT(lexfix_init(&f, "5 % 3 %11 x & 7 &7") == 0);
    ASSERT(check_num(&f, 5) == 0);
    ASSERT(check(&f, '%') == 0);
    ASSERT(check_num(&f, 3) == 0);
    ASSERT(check_num(&f, 3) == 0);
    ASSERT(check_str(&f, TOK_IDENT, "x") == 0);
    ASSERT(check(&f, '&') == 0);
    ASSERT(check_num(&f, 7) == 0);
    ASSERT(check_num(&f, 7) == 0);
    lexfix_free(&f);
    return 0;
}

static int string_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "\"hello\" \"a\\nb\" \"q\\\"q\" \"\"") == 0);
    ASSERT(check_string(&f, "hello") == 0);
    ASSERT(check_string(&f, "a\nb") == 0);
    ASSERT(check_string(&f, "q\"q") == 0);
    ASSERT(check_string(&f, "") == 0);
    lexfix_free(&f);

    /* Unterminated strings do not run off the buffer. */
    ASSERT(lexfix_init(&f, "\"oops\n") == 0);
    ASSERT(check(&f, TOK_INVALID) == 0);
    lexfix_free(&f);
    return 0;
}

static int comment_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "; whole line\nnop ; trailing\n; another\nhalt\n") == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_NOP) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_HALT) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    lexfix_free(&f);
    return 0;
}

static int continuation_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "db 1, \\\n   2, \\\n   3\n") == 0);
    ASSERT(check(&f, TOK_KW_DB) == 0);
    ASSERT(check_num(&f, 1) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check_num(&f, 2) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check_num(&f, 3) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    lexfix_free(&f);
    return 0;
}

static int macro_arg_test(void)
{
    lexfix_t f;

    /* Outside a macro there is nothing for \\1 to refer to. */
    ASSERT(lexfix_init(&f, "ld a, \\1\n") == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_A) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, TOK_INVALID) == 0);
    lexfix_free(&f);

    /*
     * Inside one, the argument's text is spliced in and the caller sees its
     * tokens -- there is no placeholder token to interpret later.
     */
    ASSERT(lexfix_init(&f, "") == 0);
    char **args = calloc(2, sizeof(*args));
    ASSERT(args != NULL);
    args[0] = strdup("$42");
    args[1] = strdup("b");
    static const char body[] = "ld a, \\1\nld \\2, a\n";
    ASSERT(lexer_push_macro(&f.l, body, sizeof(body) - 1, args, 2, 7, "macro") == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_A) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check_num(&f, 0x42) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_LD) == 0);
    ASSERT(check(&f, TOK_B) == 0);
    ASSERT(check(&f, ',') == 0);
    ASSERT(check(&f, TOK_A) == 0);
    lexfix_free(&f);
    return 0;
}

static int unique_label_test(void)
{
    /* \\@ expands to a per-invocation suffix, so labels inside a macro do
     * not collide between invocations. */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "") == 0);
    char **args = calloc(1, sizeof(*args));
    ASSERT(args != NULL);
    static const char body[] = ".loop\\@\n";
    ASSERT(lexer_push_macro(&f.l, body, sizeof(body) - 1, args, 0, 3, "macro") == 0);
    /* The expansion glues to the name: one symbol, not two tokens. */
    ASSERT(check_str(&f, TOK_LOCAL, ".loop_u3") == 0);
    lexfix_free(&f);
    return 0;
}

static int rept_context_test(void)
{
    /* A REPT context serves the same body again until its count runs out. */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "") == 0);
    static const char body[] = "nop\n";
    ASSERT(lexer_push_rept(&f.l, body, sizeof(body) - 1, 3, "rept") == 0);
    for (int i = 0; i < 3; ++i) {
        ASSERT(check(&f, TOK_NOP) == 0);
        ASSERT(check(&f, TOK_EOL) == 0);
    }
    ASSERT(check(&f, TOK_EOF) == 0);
    lexfix_free(&f);
    return 0;
}

static int position_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "nop\n  halt\n") == 0);
    tok_t *t = lexer_next(&f.l);
    ASSERT(t->type == TOK_NOP);
    ASSERT(t->line == 1);
    ASSERT(t->col == 1);
    ASSERT(strcmp(t->file, "test.asm") == 0);
    tok_destroy(t);
    ASSERT(check(&f, TOK_EOL) == 0);
    t = lexer_next(&f.l);
    ASSERT(t->type == TOK_HALT);
    ASSERT(t->line == 2);
    ASSERT(t->col == 3);
    tok_destroy(t);
    lexfix_free(&f);
    return 0;
}

static int eof_test(void)
{
    /* EOF is a real token and repeats, so callers never see NULL. */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "nop") == 0);
    ASSERT(check(&f, TOK_NOP) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_EOF) == 0);
    ASSERT(check(&f, TOK_EOF) == 0);
    ASSERT(check(&f, TOK_EOF) == 0);
    lexfix_free(&f);
    return 0;
}

static int include_test(void)
{
    /*
     * Tokens flow transparently out of the included context and resume in the
     * parent at the right place. Registering the include as an in-memory
     * source means source_load() finds it in the cache without disk access.
     */
    lexfix_t f;
    ASSERT(lexfix_init(&f, "nop\nhalt\n") == 0);
    ASSERT(source_add_string(f.ss, "inc.asm", "di\nei\n", 6) != NULL);

    ASSERT(check(&f, TOK_NOP) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(lexer_push_file(&f.l, "inc.asm", NULL, 1) == 0);
    ASSERT(strcmp(lexer_current_file(&f.l), "inc.asm") == 0);
    ASSERT(check(&f, TOK_DI) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_EI) == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    /* Popping the include resumes the parent where it left off. */
    ASSERT(check(&f, TOK_HALT) == 0);
    ASSERT(strcmp(lexer_current_file(&f.l), "test.asm") == 0);
    ASSERT(check(&f, TOK_EOL) == 0);
    ASSERT(check(&f, TOK_EOF) == 0);
    lexfix_free(&f);
    return 0;
}

static int include_missing_test(void)
{
    lexfix_t f;
    ASSERT(lexfix_init(&f, "nop\n") == 0);
    ASSERT(lexer_push_file(&f.l, "no_such_file_xyz.inc", NULL, 1) == -1);
    /* The stack is untouched, so lexing continues normally. */
    ASSERT(check(&f, TOK_NOP) == 0);
    lexfix_free(&f);
    return 0;
}

void lex_test(void)
{
    ut_run(keyword_table_test);
    ut_run(basic_test);
    ut_run(case_test);
    ut_run(ident_test);
    ut_run(number_test);
    ut_run(operator_test);
    ut_run(string_test);
    ut_run(comment_test);
    ut_run(continuation_test);
    ut_run(macro_arg_test);
    ut_run(unique_label_test);
    ut_run(rept_context_test);
    ut_run(position_test);
    ut_run(eof_test);
    ut_run(include_test);
    ut_run(include_missing_test);
}
