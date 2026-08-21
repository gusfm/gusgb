#ifndef GBAS_TOK_H
#define GBAS_TOK_H

#include <stddef.h>

/*
 * Tokens are zero-copy: `sval` points into a source_t buffer (or a macro
 * expansion buffer) and is NOT NUL-terminated. Compare with tok_is() or
 * length-first memcmp; print with "%.*s", t->len, t->sval.
 *
 * Values below 0x100 are reserved so single-character punctuation can use its
 * own ASCII code as its token type: tok->type == '(' and so on.
 */
/* clang-format off */
typedef enum {
    TOK_EOF = 0, /* end of all input */
    TOK_EOL = 1, /* end of statement (newline) */

    TOK_IDENT = 0x100, /* Label, wRAMSymbol */
    TOK_LOCAL,         /* .localLabel */
    TOK_NUM,           /* decoded into ival */
    TOK_STRING,        /* raw span between the quotes; decode via tok_string_decode() */
    TOK_MACRO_ARG,     /* \1 .. \9 -> ival 1..9; \@ -> ival 0 */

    /* multi-character operators */
    TOK_SHL,    /* <<  */
    TOK_SHR,    /* >>  */
    TOK_EQ,     /* ==  */
    TOK_NE,     /* !=  */
    TOK_LE,     /* <=  */
    TOK_GE,     /* >=  */
    TOK_LOGAND, /* &&  */
    TOK_LOGOR,  /* ||  */

    /* 8-bit registers */
    TOK_A, TOK_B, TOK_C, TOK_D, TOK_E, TOK_H, TOK_L,
    /* 16-bit registers */
    TOK_AF, TOK_BC, TOK_DE, TOK_HL, TOK_SP,
    /* [hli] / [hld] spellings; [hl+] and [hl-] are built from TOK_HL + '+'/'-' */
    TOK_HLI, TOK_HLD,
    /* conditions; carry reuses TOK_C, disambiguated by operand position */
    TOK_NZ, TOK_Z, TOK_NC,

    /* mnemonics */
    TOK_ADC, TOK_ADD, TOK_AND, TOK_BIT, TOK_CALL, TOK_CCF, TOK_CP, TOK_CPL,
    TOK_DAA, TOK_DEC, TOK_DI, TOK_EI, TOK_HALT, TOK_INC, TOK_JP, TOK_JR,
    TOK_LD, TOK_LDD, TOK_LDH, TOK_LDI, TOK_NOP, TOK_OR, TOK_POP, TOK_PUSH,
    TOK_RES, TOK_RET, TOK_RETI, TOK_RL, TOK_RLA, TOK_RLC, TOK_RLCA, TOK_RR,
    TOK_RRA, TOK_RRC, TOK_RRCA, TOK_RST, TOK_SBC, TOK_SCF, TOK_SET, TOK_SLA,
    TOK_SRA, TOK_SRL, TOK_STOP, TOK_SUB, TOK_SWAP, TOK_XOR,

    /* section kinds and attributes */
    TOK_KW_SECTION, TOK_KW_ROM0, TOK_KW_ROMX, TOK_KW_VRAM, TOK_KW_SRAM,
    TOK_KW_WRAM0, TOK_KW_WRAMX, TOK_KW_OAM, TOK_KW_HRAM,
    TOK_KW_BANK,  /* both SECTION ...,BANK[n] and the BANK(sym) function */
    TOK_KW_ALIGN,

    /* directives */
    TOK_KW_INCLUDE, TOK_KW_INCBIN,
    TOK_KW_DB, TOK_KW_DW, TOK_KW_DL, TOK_KW_DS,
    TOK_KW_DEF,   /* both DEF x EQU n and the DEF(sym) function */
    TOK_KW_REDEF, TOK_KW_EQU, TOK_KW_EQUS,
    TOK_KW_MACRO, TOK_KW_ENDM, TOK_KW_SHIFT,
    TOK_KW_REPT, TOK_KW_FOR, TOK_KW_ENDR, TOK_KW_BREAK,
    TOK_KW_IF, TOK_KW_ELIF, TOK_KW_ELSE, TOK_KW_ENDC,
    TOK_KW_EXPORT, TOK_KW_GLOBAL,
    TOK_KW_PRINT, TOK_KW_PRINTLN, TOK_KW_WARN, TOK_KW_FAIL, TOK_KW_ASSERT,

    /* expression built-ins */
    TOK_KW_HIGH, TOK_KW_LOW, TOK_KW_SIZEOF, TOK_KW_STARTOF,

    TOK_INVALID
} tok_type_t;
/* clang-format on */

typedef struct {
    tok_type_t type;
    const char *sval; /* slice into a source buffer; NOT NUL-terminated */
    int len;
    long ival; /* decoded value for TOK_NUM / TOK_MACRO_ARG */
    int line;
    int col;
    const char *file; /* borrowed from the source_t; never freed here */
} tok_t;

tok_t *tok_create(tok_type_t type, const char *start, const char *end, int line, int col,
                  const char *file);
void tok_destroy(tok_t *t);

/*
 * Decode a TOK_STRING's escapes into `out`, returning the decoded length.
 * Decoding only ever shrinks, so an out buffer of t->len bytes always fits.
 * Writes at most outcap bytes.
 */
size_t tok_string_decode(const tok_t *t, char *out, size_t outcap);

/* Case-sensitive compare of a token's text against a NUL-terminated string. */
int tok_is(const tok_t *t, const char *s);

/* Render a token type for diagnostics into `buf` ("'('", "identifier", "ld"). */
const char *tok_type_str(tok_type_t type, char *buf, size_t len);

/*
 * Look up an identifier slice in the keyword table. Keywords are matched
 * case-insensitively (rgbasm rule); symbols remain case-sensitive.
 * Returns TOK_IDENT when the slice is not a keyword.
 */
tok_type_t tok_keyword(const char *s, int len);

/*
 * Test hooks for walking the keyword table: bsearch silently degrades a
 * mis-sorted entry into "not a keyword", so the unit tests assert both the
 * ordering and that every entry is reachable through tok_keyword().
 */
size_t tok_keyword_count(void);
const char *tok_keyword_name(size_t i, tok_type_t *type);

#endif /* GBAS_TOK_H */
