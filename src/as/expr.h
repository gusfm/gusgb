#ifndef GBAS_EXPR_H
#define GBAS_EXPR_H

#include "pstream.h"
#include "symtab.h"

/*
 * Constant expressions. A reference to a label that has not been seen yet is
 * perfectly legal, so an expression is kept as a tree and evaluated later,
 * once every symbol is known and sections have been placed.
 */

typedef enum {
    EX_NUM,    /* literal */
    EX_SYM,    /* symbol reference, possibly still undefined */
    EX_PC,     /* @ */
    EX_UNARY,  /* op is '-', '+', '~', '!', HIGH or LOW */
    EX_BINARY, /* op is the operator's token type */
    EX_DEF,    /* DEF(sym) */
    EX_BANK,   /* BANK(sym) */
} expr_kind_t;

typedef struct expr {
    expr_kind_t kind;
    int op;
    struct expr *lhs;
    struct expr *rhs;
    long num;   /* EX_NUM */
    char *name; /* EX_SYM / EX_DEF / EX_BANK, owned */
    const char *file;
    int line;
    int col;
} expr_t;

typedef enum {
    EXPR_OK = 0,
    EXPR_UNDEFINED, /* a referenced symbol has no value yet */
    EXPR_DIV_ZERO,
    EXPR_UNSUPPORTED, /* e.g. @ outside a section */
    EXPR_UNPLACED,    /* a label whose section has no address yet */
} expr_status_t;

typedef struct {
    symtab_t *st;
    long pc;      /* value substituted for @ */
    int pc_valid; /* 0 when @ has no meaning here */

    /*
     * Resolves a label symbol to an absolute address, returning non-zero when
     * it cannot yet be known -- a label in a section that has not been placed.
     * NULL means "use sym->offset directly", which is what the unit tests
     * want; image.c and parser.c supply real ones.
     */
    int (*label_addr)(const sym_t *s, void *ud, long *out);
    void *ud;

    /* Filled in when evaluation fails. */
    const char *undef_name;
    const expr_t *err_at;
} expr_eval_t;

/*
 * Parse one expression. `local_scope` is the name of the enclosing global
 * label, used to qualify .local references ('.loop' under 'Entry' becomes
 * 'Entry.loop'); NULL means local labels are taken at face value.
 * Returns NULL after reporting a syntax error.
 */
expr_t *expr_parse(pstream_t *ps, lexer_t *lx, const char *local_scope);

void expr_destroy(expr_t *e);

/* Evaluate. On failure, ev->err_at and ev->undef_name describe the problem. */
expr_status_t expr_eval(const expr_t *e, expr_eval_t *ev, long *out);

/* Set up an evaluation context with sensible defaults. */
void expr_eval_init(expr_eval_t *ev, symtab_t *st);

/*
 * Substitute the current value of every defined constant into the tree and
 * fold the parts that become literal. Labels, undefined symbols and @ are
 * left alone, because their values only exist after sections are placed.
 *
 * This has to happen where the expression is written, not where the patch is
 * resolved: a redefinable symbol -- a FOR variable, _NARG, or anything
 * defined with '=' -- will have moved on by then.
 */
void expr_fold(expr_t *e, symtab_t *st);

/* Human-readable form of a status, for diagnostics. */
const char *expr_strerror(expr_status_t st);

#endif /* GBAS_EXPR_H */
