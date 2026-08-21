#ifndef GBAS_PARSER_H
#define GBAS_PARSER_H

#include "image.h"
#include "lexer.h"
#include "pstream.h"
#include "source.h"
#include "symtab.h"

#define PARSER_MAX_ERRORS 20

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
