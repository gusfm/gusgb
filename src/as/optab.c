#include "optab.h"
#include <stdlib.h>

/* Operand patterns a table row can require. */
typedef enum {
    P_NONE = 0,
    /* exact 8-bit registers */
    P_A,
    /* any of b,c,d,e,h,l,[hl],a -- supplies a 3-bit field */
    P_R8,
    /* exact 16-bit registers */
    P_AF,
    P_HL,
    P_SP,
    P_R16,    /* bc,de,hl,sp -- 2-bit field */
    P_R16STK, /* bc,de,hl,af -- 2-bit field */
    /* memory operands */
    P_MEM_BC,
    P_MEM_DE,
    P_MEM_HL,
    P_MEM_HLI,
    P_MEM_HLD,
    P_MEM_C,
    P_MEM_N16,
    P_MEM_N8, /* ldh [n8] */
    /* immediates */
    P_N8,
    P_N16,
    P_E8, /* jr displacement, pc-relative */
    P_S8, /* signed byte immediate: add sp, n */
    P_SP_E8,
    P_COND, /* nz,z,nc,c -- 2-bit field */
    P_VEC,  /* rst target, folded into the opcode */
    P_BIT,  /* 0..7, folded into the opcode */
} pattern_t;

/* Row flags: where each operand's field lands in the opcode. */
#define I_CB 0x01   /* emit a $CB prefix */
#define I_1S0 0x02  /* operand 1's field, unshifted */
#define I_1S3 0x04  /* operand 1's field, << 3 */
#define I_1S4 0x08  /* operand 1's field, << 4 */
#define I_2S0 0x10  /* operand 2's field, unshifted */
#define I_2S4 0x40  /* operand 2's field, << 4 */
#define I_PAD0 0x80 /* emit a trailing $00 (stop) */

typedef struct {
    tok_type_t mnem;
    pattern_t p1, p2;
    uint8_t base;
    uint8_t flags;
} insn_t;

/* clang-format off */

/*
 * Ordered so that specific forms are tried before general ones. Within a
 * mnemonic the patterns are disjoint, so order only matters for readability.
 */
static const insn_t insns[] = {
    /* no operands */
    { TOK_NOP,  P_NONE, P_NONE, 0x00, 0 },
    { TOK_RLCA, P_NONE, P_NONE, 0x07, 0 },
    { TOK_RRCA, P_NONE, P_NONE, 0x0f, 0 },
    { TOK_RLA,  P_NONE, P_NONE, 0x17, 0 },
    { TOK_RRA,  P_NONE, P_NONE, 0x1f, 0 },
    { TOK_DAA,  P_NONE, P_NONE, 0x27, 0 },
    { TOK_CPL,  P_NONE, P_NONE, 0x2f, 0 },
    { TOK_SCF,  P_NONE, P_NONE, 0x37, 0 },
    { TOK_CCF,  P_NONE, P_NONE, 0x3f, 0 },
    { TOK_HALT, P_NONE, P_NONE, 0x76, 0 },
    { TOK_DI,   P_NONE, P_NONE, 0xf3, 0 },
    { TOK_EI,   P_NONE, P_NONE, 0xfb, 0 },
    { TOK_RETI, P_NONE, P_NONE, 0xd9, 0 },
    { TOK_STOP, P_NONE, P_NONE, 0x10, I_PAD0 },
    { TOK_STOP, P_N8,   P_NONE, 0x10, 0 },

    /* ld */
    { TOK_LD, P_R8,      P_R8,     0x40, I_1S3 | I_2S0 },
    { TOK_LD, P_R8,      P_N8,     0x06, I_1S3 },
    { TOK_LD, P_R16,     P_N16,    0x01, I_1S4 },
    { TOK_LD, P_MEM_BC,  P_A,      0x02, 0 },
    { TOK_LD, P_MEM_DE,  P_A,      0x12, 0 },
    { TOK_LD, P_MEM_HLI, P_A,      0x22, 0 },
    { TOK_LD, P_MEM_HLD, P_A,      0x32, 0 },
    { TOK_LD, P_A,       P_MEM_BC, 0x0a, 0 },
    { TOK_LD, P_A,       P_MEM_DE, 0x1a, 0 },
    { TOK_LD, P_A,       P_MEM_HLI,0x2a, 0 },
    { TOK_LD, P_A,       P_MEM_HLD,0x3a, 0 },
    { TOK_LD, P_MEM_N16, P_SP,     0x08, 0 },
    { TOK_LD, P_MEM_N16, P_A,      0xea, 0 },
    { TOK_LD, P_A,       P_MEM_N16,0xfa, 0 },
    { TOK_LD, P_MEM_C,   P_A,      0xe2, 0 },
    { TOK_LD, P_A,       P_MEM_C,  0xf2, 0 },
    { TOK_LD, P_HL,      P_SP_E8,  0xf8, 0 },
    { TOK_LD, P_SP,      P_HL,     0xf9, 0 },

    /* ldh */
    { TOK_LDH, P_MEM_N8, P_A,      0xe0, 0 },
    { TOK_LDH, P_A,      P_MEM_N8, 0xf0, 0 },
    { TOK_LDH, P_MEM_C,  P_A,      0xe2, 0 },
    { TOK_LDH, P_A,      P_MEM_C,  0xf2, 0 },

    /* ldi / ldd, kept for sources that predate [hl+] */
    { TOK_LDI, P_MEM_HL, P_A,      0x22, 0 },
    { TOK_LDI, P_A,      P_MEM_HL, 0x2a, 0 },
    { TOK_LDD, P_MEM_HL, P_A,      0x32, 0 },
    { TOK_LDD, P_A,      P_MEM_HL, 0x3a, 0 },

    /* 8-bit arithmetic; rgbasm accepts both `add a, b` and `add b` */
    { TOK_ADD, P_A,  P_R8,  0x80, I_2S0 },
    { TOK_ADD, P_A,  P_N8,  0xc6, 0 },
    { TOK_ADD, P_HL, P_R16, 0x09, I_2S4 },
    { TOK_ADD, P_SP, P_S8,  0xe8, 0 },
    { TOK_ADD, P_R8, P_NONE,0x80, I_1S0 },
    { TOK_ADD, P_N8, P_NONE,0xc6, 0 },

    { TOK_ADC, P_A,  P_R8,  0x88, I_2S0 },
    { TOK_ADC, P_A,  P_N8,  0xce, 0 },
    { TOK_ADC, P_R8, P_NONE,0x88, I_1S0 },
    { TOK_ADC, P_N8, P_NONE,0xce, 0 },

    { TOK_SUB, P_A,  P_R8,  0x90, I_2S0 },
    { TOK_SUB, P_A,  P_N8,  0xd6, 0 },
    { TOK_SUB, P_R8, P_NONE,0x90, I_1S0 },
    { TOK_SUB, P_N8, P_NONE,0xd6, 0 },

    { TOK_SBC, P_A,  P_R8,  0x98, I_2S0 },
    { TOK_SBC, P_A,  P_N8,  0xde, 0 },
    { TOK_SBC, P_R8, P_NONE,0x98, I_1S0 },
    { TOK_SBC, P_N8, P_NONE,0xde, 0 },

    { TOK_AND, P_A,  P_R8,  0xa0, I_2S0 },
    { TOK_AND, P_A,  P_N8,  0xe6, 0 },
    { TOK_AND, P_R8, P_NONE,0xa0, I_1S0 },
    { TOK_AND, P_N8, P_NONE,0xe6, 0 },

    { TOK_XOR, P_A,  P_R8,  0xa8, I_2S0 },
    { TOK_XOR, P_A,  P_N8,  0xee, 0 },
    { TOK_XOR, P_R8, P_NONE,0xa8, I_1S0 },
    { TOK_XOR, P_N8, P_NONE,0xee, 0 },

    { TOK_OR,  P_A,  P_R8,  0xb0, I_2S0 },
    { TOK_OR,  P_A,  P_N8,  0xf6, 0 },
    { TOK_OR,  P_R8, P_NONE,0xb0, I_1S0 },
    { TOK_OR,  P_N8, P_NONE,0xf6, 0 },

    { TOK_CP,  P_A,  P_R8,  0xb8, I_2S0 },
    { TOK_CP,  P_A,  P_N8,  0xfe, 0 },
    { TOK_CP,  P_R8, P_NONE,0xb8, I_1S0 },
    { TOK_CP,  P_N8, P_NONE,0xfe, 0 },

    /* inc / dec */
    { TOK_INC, P_R8,  P_NONE, 0x04, I_1S3 },
    { TOK_INC, P_R16, P_NONE, 0x03, I_1S4 },
    { TOK_DEC, P_R8,  P_NONE, 0x05, I_1S3 },
    { TOK_DEC, P_R16, P_NONE, 0x0b, I_1S4 },

    /* stack */
    { TOK_PUSH, P_R16STK, P_NONE, 0xc5, I_1S4 },
    { TOK_POP,  P_R16STK, P_NONE, 0xc1, I_1S4 },

    /* control flow */
    { TOK_JP,   P_HL,     P_NONE, 0xe9, 0 },
    { TOK_JP,   P_MEM_HL, P_NONE, 0xe9, 0 },
    { TOK_JP,   P_COND,   P_N16,  0xc2, I_1S3 },
    { TOK_JP,   P_N16,    P_NONE, 0xc3, 0 },
    { TOK_JR,   P_COND,   P_E8,   0x20, I_1S3 },
    { TOK_JR,   P_E8,     P_NONE, 0x18, 0 },
    { TOK_CALL, P_COND,   P_N16,  0xc4, I_1S3 },
    { TOK_CALL, P_N16,    P_NONE, 0xcd, 0 },
    { TOK_RET,  P_COND,   P_NONE, 0xc0, I_1S3 },
    { TOK_RET,  P_NONE,   P_NONE, 0xc9, 0 },
    { TOK_RST,  P_VEC,    P_NONE, 0xc7, 0 },

    /* CB-prefixed shifts and rotates */
    { TOK_RLC,  P_R8, P_NONE, 0x00, I_CB | I_1S0 },
    { TOK_RRC,  P_R8, P_NONE, 0x08, I_CB | I_1S0 },
    { TOK_RL,   P_R8, P_NONE, 0x10, I_CB | I_1S0 },
    { TOK_RR,   P_R8, P_NONE, 0x18, I_CB | I_1S0 },
    { TOK_SLA,  P_R8, P_NONE, 0x20, I_CB | I_1S0 },
    { TOK_SRA,  P_R8, P_NONE, 0x28, I_CB | I_1S0 },
    { TOK_SWAP, P_R8, P_NONE, 0x30, I_CB | I_1S0 },
    { TOK_SRL,  P_R8, P_NONE, 0x38, I_CB | I_1S0 },

    /* CB-prefixed bit operations */
    { TOK_BIT, P_BIT, P_R8, 0x40, I_CB | I_2S0 },
    { TOK_RES, P_BIT, P_R8, 0x80, I_CB | I_2S0 },
    { TOK_SET, P_BIT, P_R8, 0xc0, I_CB | I_2S0 },
};

/* clang-format on */

#define NUM_INSNS (sizeof(insns) / sizeof(insns[0]))

int optab_is_mnemonic(tok_type_t t)
{
    for (size_t i = 0; i < NUM_INSNS; ++i) {
        if (insns[i].mnem == t) {
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------- matching */

/* Field value for the 3-bit register slot: B=0 C=1 D=2 E=3 H=4 L=5 [HL]=6 A=7 */
/* clang-format off */
static int reg8_field(const operand_t *o)
{
    if (o->kind == A_MEM_REG) {
        return 6; /* [hl] */
    }
    switch ((int)o->tok) {
        case TOK_B: return 0;
        case TOK_C: return 1;
        case TOK_D: return 2;
        case TOK_E: return 3;
        case TOK_H: return 4;
        case TOK_L: return 5;
        case TOK_A: return 7;
        default: return -1;
    }
}
/* clang-format on */

/* clang-format off */
static int r16_field(const operand_t *o)
{
    switch ((int)o->tok) {
        case TOK_BC: return 0;
        case TOK_DE: return 1;
        case TOK_HL: return 2;
        case TOK_SP: return 3;
        default: return -1;
    }
}
/* clang-format on */

/* clang-format off */
static int r16stk_field(const operand_t *o)
{
    switch ((int)o->tok) {
        case TOK_BC: return 0;
        case TOK_DE: return 1;
        case TOK_HL: return 2;
        case TOK_AF: return 3;
        default: return -1;
    }
}
/* clang-format on */

/* clang-format off */
static int cond_field(const operand_t *o)
{
    switch ((int)o->tok) {
        case TOK_NZ: return 0;
        case TOK_Z: return 1;
        case TOK_NC: return 2;
        case TOK_C: return 3;
        default: return -1;
    }
}
/* clang-format on */

/* Does `o` satisfy `p`? On success *field receives the variable bits, or 0. */
static int match(pattern_t p, const operand_t *o, int *field)
{
    *field = 0;

    switch (p) {
        case P_NONE:
            return o->kind == A_NONE;

        case P_A:
            return o->kind == A_REG && o->tok == TOK_A;
        case P_AF:
            return o->kind == A_REG && o->tok == TOK_AF;
        case P_HL:
            return o->kind == A_REG && o->tok == TOK_HL;
        case P_SP:
            return o->kind == A_REG && o->tok == TOK_SP;

        case P_R8:
            /* [hl] participates as register 6; other memory operands do not. */
            if (o->kind == A_MEM_REG && o->tok != TOK_HL) {
                return 0;
            }
            if (o->kind != A_REG && o->kind != A_MEM_REG) {
                return 0;
            }
            *field = reg8_field(o);
            return *field >= 0;

        case P_R16:
            if (o->kind != A_REG) {
                return 0;
            }
            *field = r16_field(o);
            return *field >= 0;

        case P_R16STK:
            if (o->kind != A_REG) {
                return 0;
            }
            *field = r16stk_field(o);
            return *field >= 0;

        case P_COND:
            /* nz/z/nc arrive as A_COND; bare `c` is lexed as the register. */
            if (o->kind == A_COND || (o->kind == A_REG && o->tok == TOK_C)) {
                *field = cond_field(o);
                return *field >= 0;
            }
            return 0;

        case P_MEM_BC:
            return o->kind == A_MEM_REG && o->tok == TOK_BC;
        case P_MEM_DE:
            return o->kind == A_MEM_REG && o->tok == TOK_DE;
        case P_MEM_HL:
            return o->kind == A_MEM_REG && o->tok == TOK_HL;
        case P_MEM_HLI:
            return o->kind == A_MEM_REG && o->tok == TOK_HLI;
        case P_MEM_HLD:
            return o->kind == A_MEM_REG && o->tok == TOK_HLD;
        case P_MEM_C:
            return o->kind == A_MEM_REG && o->tok == TOK_C;

        case P_MEM_N16:
        case P_MEM_N8:
            return o->kind == A_MEM_EXPR;

        case P_N8:
        case P_N16:
        case P_E8:
        case P_S8:
        case P_VEC:
        case P_BIT:
            return o->kind == A_EXPR;

        case P_SP_E8:
            return o->kind == A_SP_EXPR;
    }
    return 0;
}

/* The patch kind an immediate pattern needs, or -1 when it takes no bytes. */
static int pattern_patch(pattern_t p)
{
    switch (p) {
        case P_N8:
        case P_S8:
        case P_SP_E8:
            return PATCH_U8;
        case P_N16:
        case P_MEM_N16:
            return PATCH_U16;
        case P_MEM_N8:
            return PATCH_LDH;
        case P_E8:
            return PATCH_S8_PCREL;
        case P_VEC:
            return PATCH_RST;
        case P_BIT:
            return PATCH_BIT;
        default:
            return -1;
    }
}

/* ------------------------------------------------------------- encoding */

static void free_operands(operand_t *ops, int nops)
{
    for (int i = 0; i < nops; ++i) {
        expr_destroy(ops[i].expr);
        ops[i].expr = NULL;
    }
}

int optab_encode(image_t *im, lexer_t *lx, const tok_t *mnem_tok, operand_t *ops, int nops)
{
    operand_t none = {A_NONE, TOK_EOF, NULL, NULL, 0, 0};
    const operand_t *o1 = nops > 0 ? &ops[0] : &none;
    const operand_t *o2 = nops > 1 ? &ops[1] : &none;

    for (size_t i = 0; i < NUM_INSNS; ++i) {
        const insn_t *in = &insns[i];
        int f1 = 0, f2 = 0;

        if (in->mnem != mnem_tok->type) {
            continue;
        }
        if (!match(in->p1, o1, &f1) || !match(in->p2, o2, &f2)) {
            continue;
        }

        /* `ld [hl], [hl]` would encode as halt, so rgbasm rejects it. */
        if (in->mnem == TOK_LD && in->p1 == P_R8 && in->p2 == P_R8 && f1 == 6 && f2 == 6) {
            lexer_error_at(lx, mnem_tok, "'ld [hl], [hl]' is not a valid instruction");
            free_operands(ops, nops);
            return -1;
        }

        size_t insn_off = image_offset(im);
        uint8_t opcode = in->base;
        if (in->flags & I_1S0) {
            opcode |= (uint8_t)f1;
        }
        if (in->flags & I_1S3) {
            opcode |= (uint8_t)(f1 << 3);
        }
        if (in->flags & I_1S4) {
            opcode |= (uint8_t)(f1 << 4);
        }
        if (in->flags & I_2S0) {
            opcode |= (uint8_t)f2;
        }
        if (in->flags & I_2S4) {
            opcode |= (uint8_t)(f2 << 4);
        }

        if (in->flags & I_CB) {
            image_emit_u8(im, 0xcb);
        }
        image_emit_u8(im, opcode);

        /*
         * Immediates follow the opcode, in operand order. P_BIT and P_VEC are
         * the exception: they fold into the opcode byte already emitted, and
         * image_emit_patch() aims them backwards at it.
         */
        const pattern_t pats[2] = {in->p1, in->p2};
        const operand_t *opnds[2] = {o1, o2};
        for (int k = 0; k < 2; ++k) {
            int kind = pattern_patch(pats[k]);
            if (kind < 0) {
                continue;
            }
            operand_t *o = (operand_t *)opnds[k];
            image_emit_patch(im, (patch_kind_t)kind, o->expr, insn_off, o->file, o->line, o->col);
            o->expr = NULL; /* ownership passed to the patch */
        }

        if (in->flags & I_PAD0) {
            image_emit_u8(im, 0x00);
        }

        free_operands(ops, nops);
        return 0;
    }

    char name[64];
    tok_type_str(mnem_tok->type, name, sizeof(name));
    if (nops == 0) {
        lexer_error_at(lx, mnem_tok, "%s takes operands", name);
    } else {
        lexer_error_at(lx, mnem_tok, "invalid operands for %s", name);
    }
    free_operands(ops, nops);
    return -1;
}
