#ifndef GBAS_PARSER_H
#define GBAS_PARSER_H

#include "image.h"
#include "lexer.h"
#include "pstream.h"
#include "source.h"
#include "symtab.h"

#define PARSER_MAX_ERRORS 20
#define PARSER_MAX_COND 32
#define PARSER_MAX_MACRO_ARGS 32

typedef enum {
    PEND_NONE = 0,
    PEND_INCLUDE,
    PEND_MACRO_DEF,  /* capture the body of the macro just named */
    PEND_MACRO_CALL, /* push a macro body with its arguments bound */
    PEND_REPT,       /* capture a body and serve it `count` times */
    PEND_FOR,
} pending_kind_t;

/* One level of IF/ELIF/ELSE nesting. */
typedef struct {
    int taken;  /* a branch of this chain has already been taken */
    int active; /* statements at this level are being assembled */
} cond_t;

typedef struct {
    lexer_t *lx;
    pstream_t ps;
    symtab_t *st;
    image_t *im;
    source_set_t *ss; /* for INCBIN; borrowed */
    char *cur_global; /* enclosing global label, for .local scoping; owned */
    /*
     * INCLUDE cannot switch contexts mid-statement: the parser still holds
     * the including file's end-of-line as lookahead, and pushing first would
     * attribute the included file's first token to the parent's statement.
     * The path is parked here and pushed once the statement is complete.
     */
    char *pending_include;
    const char *pending_include_from;
    int pending_include_line;
    int pending_origin_line; /* line the deferred push was written on */

    /*
     * Anything that switches the lexer to a different source is deferred the
     * same way: capturing a MACRO or REPT body, and invoking a macro, all
     * happen once the current statement has been fully consumed.
     */
    pending_kind_t pending;
    char *pending_name; /* macro being defined, or the FOR variable */
    sym_t *pending_macro;
    char **pending_args;
    int pending_nargs;
    long pending_count;
    long pending_start;
    long pending_step;

    /* IF/ELIF/ELSE/ENDC nesting. */
    cond_t cond[PARSER_MAX_COND];
    int cond_depth;

    int nerrors;
} parser_t;

void parser_init(parser_t *p, lexer_t *lx, symtab_t *st, image_t *im, source_set_t *ss);
void parser_finish(parser_t *p);

/*
 * Parse the whole input, emitting into the image. Errors are reported as
 * they are found and parsing resumes at the next line, up to
 * PARSER_MAX_ERRORS. Returns the number of errors.
 */
int parser_run(parser_t *p);

#endif /* GBAS_PARSER_H */
