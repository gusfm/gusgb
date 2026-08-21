#include "tok.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NUM_KEYWORDS (sizeof(keywords) / sizeof(keywords[0]))
#define MAX_KEYWORD_LEN 15

/* clang-format off */

/*
 * Sorted by name so tok_keyword() can bsearch it. keyword_table_is_sorted()
 * is asserted by the unit tests, so a misplaced entry fails loudly rather
 * than silently degrading into "not a keyword".
 */
static const struct keyword {
    const char *str;
    tok_type_t value;
} keywords[] = {
    { "a",       TOK_A },          { "adc",     TOK_ADC },
    { "add",     TOK_ADD },        { "af",      TOK_AF },
    { "align",   TOK_KW_ALIGN },   { "and",     TOK_AND },
    { "assert",  TOK_KW_ASSERT },  { "b",       TOK_B },
    { "bank",    TOK_KW_BANK },    { "bc",      TOK_BC },
    { "bit",     TOK_BIT },        { "break",   TOK_KW_BREAK },
    { "c",       TOK_C },          { "call",    TOK_CALL },
    { "ccf",     TOK_CCF },        { "cp",      TOK_CP },
    { "cpl",     TOK_CPL },        { "d",       TOK_D },
    { "daa",     TOK_DAA },        { "db",      TOK_KW_DB },
    { "de",      TOK_DE },         { "dec",     TOK_DEC },
    { "def",     TOK_KW_DEF },     { "di",      TOK_DI },
    { "dl",      TOK_KW_DL },      { "ds",      TOK_KW_DS },
    { "dw",      TOK_KW_DW },      { "e",       TOK_E },
    { "ei",      TOK_EI },         { "elif",    TOK_KW_ELIF },
    { "else",    TOK_KW_ELSE },    { "endc",    TOK_KW_ENDC },
    { "endm",    TOK_KW_ENDM },    { "endr",    TOK_KW_ENDR },
    { "equ",     TOK_KW_EQU },     { "equs",    TOK_KW_EQUS },
    { "export",  TOK_KW_EXPORT },  { "fail",    TOK_KW_FAIL },
    { "for",     TOK_KW_FOR },     { "global",  TOK_KW_GLOBAL },
    { "h",       TOK_H },          { "halt",    TOK_HALT },
    { "high",    TOK_KW_HIGH },    { "hl",      TOK_HL },
    { "hld",     TOK_HLD },        { "hli",     TOK_HLI },
    { "hram",    TOK_KW_HRAM },    { "if",      TOK_KW_IF },
    { "inc",     TOK_INC },        { "incbin",  TOK_KW_INCBIN },
    { "include", TOK_KW_INCLUDE }, { "jp",      TOK_JP },
    { "jr",      TOK_JR },         { "l",       TOK_L },
    { "ld",      TOK_LD },         { "ldd",     TOK_LDD },
    { "ldh",     TOK_LDH },        { "ldi",     TOK_LDI },
    { "low",     TOK_KW_LOW },     { "macro",   TOK_KW_MACRO },
    { "nc",      TOK_NC },         { "nop",     TOK_NOP },
    { "nz",      TOK_NZ },         { "oam",     TOK_KW_OAM },
    { "or",      TOK_OR },         { "pop",     TOK_POP },
    { "print",   TOK_KW_PRINT },   { "println", TOK_KW_PRINTLN },
    { "push",    TOK_PUSH },       { "redef",   TOK_KW_REDEF },
    { "rept",    TOK_KW_REPT },    { "res",     TOK_RES },
    { "ret",     TOK_RET },        { "reti",    TOK_RETI },
    { "rl",      TOK_RL },         { "rla",     TOK_RLA },
    { "rlc",     TOK_RLC },        { "rlca",    TOK_RLCA },
    { "rom0",    TOK_KW_ROM0 },    { "romx",    TOK_KW_ROMX },
    { "rr",      TOK_RR },         { "rra",     TOK_RRA },
    { "rrc",     TOK_RRC },        { "rrca",    TOK_RRCA },
    { "rst",     TOK_RST },        { "sbc",     TOK_SBC },
    { "scf",     TOK_SCF },        { "section", TOK_KW_SECTION },
    { "set",     TOK_SET },        { "shift",   TOK_KW_SHIFT },
    { "sizeof",  TOK_KW_SIZEOF },  { "sla",     TOK_SLA },
    { "sp",      TOK_SP },         { "sra",     TOK_SRA },
    { "sram",    TOK_KW_SRAM },    { "srl",     TOK_SRL },
    { "startof", TOK_KW_STARTOF }, { "stop",    TOK_STOP },
    { "sub",     TOK_SUB },        { "swap",    TOK_SWAP },
    { "vram",    TOK_KW_VRAM },    { "warn",    TOK_KW_WARN },
    { "wram0",   TOK_KW_WRAM0 },   { "wramx",   TOK_KW_WRAMX },
    { "xor",     TOK_XOR },        { "z",       TOK_Z },
};

/* clang-format on */

tok_t *tok_create(tok_type_t type, const char *start, const char *end, int line, int col,
                  const char *file)
{
    tok_t *t = malloc(sizeof(*t));
    if (t == NULL) {
        return NULL;
    }
    t->type = type;
    t->sval = start;
    t->len = (int)(end - start);
    t->ival = 0;
    t->line = line;
    t->col = col;
    t->file = file;
    return t;
}

void tok_destroy(tok_t *t)
{
    free(t);
}

int tok_is(const tok_t *t, const char *s)
{
    size_t len = strlen(s);
    return (size_t)t->len == len && memcmp(t->sval, s, len) == 0;
}

static int keyword_compare(const void *k1, const void *k2)
{
    const struct keyword *a = k1;
    const struct keyword *b = k2;
    return strcmp(a->str, b->str);
}

tok_type_t tok_keyword(const char *s, int len)
{
    char lower[MAX_KEYWORD_LEN + 1];

    if (len <= 0 || len > MAX_KEYWORD_LEN) {
        return TOK_IDENT;
    }
    for (int i = 0; i < len; ++i) {
        lower[i] = (char)tolower((unsigned char)s[i]);
    }
    lower[len] = '\0';

    struct keyword key = {lower, TOK_IDENT};
    const struct keyword *res = bsearch(&key, keywords, NUM_KEYWORDS, sizeof(key), keyword_compare);
    return res != NULL ? res->value : TOK_IDENT;
}

/* clang-format off */
const char *tok_type_str(tok_type_t type, char *buf, size_t len)
{
    if (type > 0x20 && type < 0x7f) {
        snprintf(buf, len, "'%c'", (char)type);
        return buf;
    }
    switch (type) {
        case TOK_EOF:    snprintf(buf, len, "end of file"); return buf;
        case TOK_EOL:    snprintf(buf, len, "end of line"); return buf;
        case TOK_IDENT:  snprintf(buf, len, "identifier"); return buf;
        case TOK_LOCAL:  snprintf(buf, len, "local label"); return buf;
        case TOK_NUM:    snprintf(buf, len, "number"); return buf;
        case TOK_STRING: snprintf(buf, len, "string"); return buf;
        case TOK_MACRO_ARG: snprintf(buf, len, "macro argument"); return buf;
        case TOK_SHL:    snprintf(buf, len, "'<<'"); return buf;
        case TOK_SHR:    snprintf(buf, len, "'>>'"); return buf;
        case TOK_EQ:     snprintf(buf, len, "'=='"); return buf;
        case TOK_NE:     snprintf(buf, len, "'!='"); return buf;
        case TOK_LE:     snprintf(buf, len, "'<='"); return buf;
        case TOK_GE:     snprintf(buf, len, "'>='"); return buf;
        case TOK_LOGAND: snprintf(buf, len, "'&&'"); return buf;
        case TOK_LOGOR:  snprintf(buf, len, "'||'"); return buf;
        default: break;
    }
    /* Keywords: recover the spelling from the table. */
    for (size_t i = 0; i < NUM_KEYWORDS; ++i) {
        if (keywords[i].value == type) {
            snprintf(buf, len, "'%s'", keywords[i].str);
            return buf;
        }
    }
    snprintf(buf, len, "<token %d>", (int)type);
    return buf;
}
/* clang-format on */

size_t tok_string_decode(const tok_t *t, char *out, size_t outcap)
{
    size_t n = 0;

    for (int i = 0; i < t->len && n < outcap; ++i) {
        char c = t->sval[i];
        if (c != '\\' || i + 1 >= t->len) {
            out[n++] = c;
            continue;
        }
        char esc = t->sval[++i];
        switch (esc) {
            case 'n':
                out[n++] = '\n';
                break;
            case 'r':
                out[n++] = '\r';
                break;
            case 't':
                out[n++] = '\t';
                break;
            case '0':
                out[n++] = '\0';
                break;
            case '\\':
                out[n++] = '\\';
                break;
            case '"':
                out[n++] = '"';
                break;
            case '\'':
                out[n++] = '\'';
                break;
            case '{':
                out[n++] = '{';
                break;
            case '}':
                out[n++] = '}';
                break;
            case ',':
                out[n++] = ',';
                break;
            default:
                /* Unknown escape: keep both characters, as rgbasm warns and does. */
                out[n++] = '\\';
                if (n < outcap) {
                    out[n++] = esc;
                }
                break;
        }
    }
    return n;
}

size_t tok_keyword_count(void)
{
    return NUM_KEYWORDS;
}

const char *tok_keyword_name(size_t i, tok_type_t *type)
{
    if (i >= NUM_KEYWORDS) {
        return NULL;
    }
    if (type != NULL) {
        *type = keywords[i].value;
    }
    return keywords[i].str;
}
