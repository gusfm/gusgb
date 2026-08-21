#ifndef GBAS_OPTAB_H
#define GBAS_OPTAB_H

#include "expr.h"
#include "image.h"
#include "lexer.h"
#include "tok.h"

/*
 * Table-driven instruction encoding.
 *
 * The parser turns each operand into an operand_t without knowing which
 * instruction form it belongs to; optab_encode() then finds the table row
 * whose operand patterns match and assembles the bytes. The variable bits of
 * the opcode (register, condition and bit-index fields) come from the
 * operands via the row's shift flags.
 */

typedef enum {
    A_NONE = 0,
    A_REG,      /* a b c d e h l af bc de hl sp */
    A_COND,     /* nz z nc  (plain `c` arrives as A_REG and matches either) */
    A_MEM_REG,  /* [bc] [de] [hl] [hl+] [hl-] [c] */
    A_MEM_EXPR, /* [expr] */
    A_EXPR,     /* expr */
    A_SP_EXPR,  /* sp + expr */
} atom_kind_t;

typedef struct {
    atom_kind_t kind;
    tok_type_t tok; /* the register or condition token, when applicable */
    expr_t *expr;   /* owned; optab_encode() consumes or destroys it */
    const char *file;
    int line;
    int col;
} operand_t;

/*
 * Encode one instruction. Consumes every operand's expression. Returns 0 on
 * success, or -1 after reporting that no form of the mnemonic matches.
 */
int optab_encode(image_t *im, lexer_t *lx, const tok_t *mnem_tok, operand_t *ops, int nops);

/* True when the token can begin an instruction. */
int optab_is_mnemonic(tok_type_t t);

#endif /* GBAS_OPTAB_H */
