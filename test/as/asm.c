#include "asm.h"
#include <stdio.h>
#include <string.h>
#include "as/image.h"
#include "as/lexer.h"
#include "as/parser.h"
#include "as/source.h"
#include "as/symtab.h"
#include "ut.h"

int as_assemble(const char *src, int quiet, uint8_t *out, size_t outcap, size_t *outlen)
{
    source_set_t *ss = source_set_create();
    symtab_t *st = symtab_create();
    lexer_t lx;
    image_t im;
    parser_t p;
    int errors = 0;

    if (ss == NULL || st == NULL) {
        return -1;
    }
    source_t *s = source_add_string(ss, "test.asm", src, strlen(src));
    if (s == NULL) {
        return -1;
    }

    lexer_init(&lx, ss);
    lx.quiet = quiet;
    lx.st = st;
    lexer_push_source(&lx, s);
    symtab_t *symtab = st;
    image_init(&im, symtab);
    parser_init(&p, &lx, symtab, &im, ss);

    errors = parser_run(&p);
    errors += image_place(&im, &lx);
    errors += image_resolve(&im, &lx);

    if (outlen != NULL) {
        *outlen = 0;
    }
    if (out != NULL && im.sections != NULL) {
        size_t n = im.sections->len < outcap ? im.sections->len : outcap;
        memcpy(out, im.sections->data, n);
        if (outlen != NULL) {
            *outlen = im.sections->len;
        }
    }

    parser_finish(&p);
    image_finish(&im);
    lexer_finish(&lx);
    symtab_destroy(st);
    source_set_destroy(ss);
    return errors;
}

int insn_is(const char *src, unsigned long expected)
{
    uint8_t buf[8];
    size_t len = 0;

    memset(buf, 0, sizeof(buf));
    int errors = as_assemble(src, 0, buf, sizeof(buf), &len);
    if (errors != 0) {
        printf("    \"%s\": %d error(s)\n", src, errors);
        return -1;
    }

    unsigned long got = 0;
    for (size_t i = 0; i < len && i < 4; ++i) {
        got |= (unsigned long)buf[i] << (8 * i);
    }
    if (got != expected) {
        printf("    \"%s\": expected %04lx, got %04lx (%zu bytes)\n", src, expected, got, len);
        return -1;
    }
    return 0;
}

int insn_err(const char *src)
{
    int errors = as_assemble(src, 1, NULL, 0, NULL);
    if (errors == 0) {
        printf("    \"%s\": expected an error, but it assembled\n", src);
        return -1;
    }
    return 0;
}

int asm_bytes_are(const char *src, const uint8_t *want, size_t nwant)
{
    uint8_t buf[256];
    size_t len = 0;

    memset(buf, 0, sizeof(buf));
    int errors = as_assemble(src, 0, buf, sizeof(buf), &len);
    if (errors != 0) {
        printf("    source failed with %d error(s)\n", errors);
        return -1;
    }
    if (len != nwant) {
        printf("    expected %zu bytes, got %zu\n", nwant, len);
        return -1;
    }
    for (size_t i = 0; i < nwant; ++i) {
        if (buf[i] != want[i]) {
            printf("    byte %zu: expected $%02x, got $%02x\n", i, want[i], buf[i]);
            return -1;
        }
    }
    return 0;
}

/*
 * Like as_assemble, but keeps the image alive long enough to place sections
 * into a whole ROM and, optionally, to look a symbol up.
 */
static int assemble_full(const char *src, int quiet, uint8_t *rom, size_t romlen,
                         const char *symname, long *symaddr)
{
    source_set_t *ss = source_set_create();
    symtab_t *st = symtab_create();
    lexer_t lx;
    image_t im;
    parser_t p;

    if (ss == NULL || st == NULL) {
        return -1;
    }
    source_t *s = source_add_string(ss, "test.asm", src, strlen(src));
    if (s == NULL) {
        return -1;
    }

    lexer_init(&lx, ss);
    lx.quiet = quiet;
    lx.st = st;
    lexer_push_source(&lx, s);
    image_init(&im, st);
    parser_init(&p, &lx, st, &im, ss);

    int errors = parser_run(&p);
    errors += image_place(&im, &lx);
    errors += image_resolve(&im, &lx);

    if (errors == 0 && rom != NULL) {
        memset(rom, 0, romlen);
        errors += image_write_rom(&im, rom, romlen, &lx);
    }
    if (errors == 0 && symname != NULL) {
        sym_t *sym = symtab_lookup(st, symname, (int)strlen(symname));
        if (sym == NULL || !sym->defined) {
            printf("    symbol \"%s\" not found\n", symname);
            errors = 1;
        } else {
            *symaddr = section_base(sym->sect) + sym->offset;
        }
    }

    parser_finish(&p);
    image_finish(&im);
    lexer_finish(&lx);
    symtab_destroy(st);
    source_set_destroy(ss);
    return errors;
}

int asm_rom(const char *src, int quiet, uint8_t *rom, size_t romlen)
{
    return assemble_full(src, quiet, rom, romlen, NULL, NULL);
}

int asm_symbol_addr(const char *src, const char *name, long *out)
{
    return assemble_full(src, 0, NULL, 0, name, out);
}
