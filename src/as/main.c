#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cart.h"
#include "image.h"
#include "lexer.h"
#include "parser.h"
#include "source.h"
#include "symtab.h"

#define ROM_SIZE 0x8000 /* 32KB: the only size a ROM0-only build needs */

typedef struct {
    const char *infile;
    const char *outfile;
    const char **incdirs;
    int nincdirs;
    int fix_header;
    const char *title;
    int cgb;
} params_t;

static void print_help(const char *argv0)
{
    fprintf(stderr, "Syntax: %s [options] -o <output.gb> <input.asm>\n", argv0);
    fprintf(stderr, "Options:\n");
    fprintf(stderr, "\t-o <file>  write the assembled ROM to <file>\n");
    fprintf(stderr, "\t-i <dir>   add <dir> to the INCLUDE search path\n");
    fprintf(stderr, "\t-g         fix the cartridge header (logo, sizes, checksums)\n");
    fprintf(stderr, "\t-t <title> ROM title, up to 15 characters (implies -g)\n");
    fprintf(stderr, "\t-C         mark the ROM as Game Boy Color (implies -g)\n");
    fprintf(stderr, "\t-h         print this help\n");
}

static int read_params(int argc, char **argv, params_t *params)
{
    int opt;

    memset(params, 0, sizeof(*params));
    params->incdirs = calloc((size_t)argc, sizeof(*params->incdirs));
    if (params->incdirs == NULL) {
        return -1;
    }

    while ((opt = getopt(argc, argv, "o:i:t:gCh")) != -1) {
        switch (opt) {
            case 'o':
                params->outfile = optarg;
                break;
            case 'i':
                params->incdirs[params->nincdirs++] = optarg;
                break;
            case 'g':
                params->fix_header = 1;
                break;
            case 't':
                params->title = optarg;
                params->fix_header = 1;
                break;
            case 'C':
                params->cgb = 0xc0;
                params->fix_header = 1;
                break;
            case 'h':
            default:
                print_help(argv[0]);
                return -1;
        }
    }

    if (optind < argc) {
        params->infile = argv[optind];
    }
    if (params->infile == NULL) {
        fprintf(stderr, "%s: no input file\n", argv[0]);
        print_help(argv[0]);
        return -1;
    }
    if (params->outfile == NULL) {
        fprintf(stderr, "%s: no output file (-o)\n", argv[0]);
        print_help(argv[0]);
        return -1;
    }
    return 0;
}

static int write_file(const char *path, const uint8_t *rom, size_t len)
{
    FILE *out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "cannot open output file '%s'\n", path);
        return -1;
    }
    if (fwrite(rom, 1, len, out) != len) {
        fprintf(stderr, "cannot write '%s'\n", path);
        fclose(out);
        return -1;
    }
    fclose(out);
    return 0;
}

/* Derive a ROM title from the output filename, as the old -g flag did. */
static void title_from_path(const char *path, char *buf, size_t cap)
{
    const char *base = strrchr(path, '/');
    base = base != NULL ? base + 1 : path;
    size_t n = 0;
    while (base[n] != '\0' && base[n] != '.' && n + 1 < cap) {
        buf[n] = base[n];
        ++n;
    }
    buf[n] = '\0';
}

int gbas(int argc, char **argv);

int gbas(int argc, char **argv)
{
    params_t params;
    source_set_t *ss = NULL;
    symtab_t *st = NULL;
    lexer_t lx;
    image_t im;
    parser_t p;
    int ret = -1;

    optind = 1; /* callable more than once in a process, e.g. from tests */
    if (read_params(argc, argv, &params) != 0) {
        free(params.incdirs);
        return -1;
    }

    ss = source_set_create();
    st = symtab_create();
    if (ss == NULL || st == NULL) {
        goto out;
    }
    for (int i = 0; i < params.nincdirs; ++i) {
        source_add_incdir(ss, params.incdirs[i]);
    }

    source_t *src = source_load(ss, params.infile, NULL);
    if (src == NULL) {
        fprintf(stderr, "cannot open input file '%s'\n", params.infile);
        goto out;
    }

    lexer_init(&lx, ss);
    lx.st = st;
    lexer_push_source(&lx, src);
    image_init(&im, st);
    parser_init(&p, &lx, st, &im, ss);

    /*
     * Parse, give every section an address, then fill in the operands that
     * could not be evaluated until the addresses were known.
     */
    int errors = parser_run(&p);
    errors += image_place(&im, &lx);
    errors += image_resolve(&im, &lx);

    if (errors == 0) {
        static uint8_t rom[ROM_SIZE];
        memset(rom, 0, sizeof(rom));
        errors += image_write_rom(&im, rom, sizeof(rom), &lx);

        if (errors == 0 && params.fix_header) {
            cart_opts_t opts;
            char title[16];
            cart_opts_default(&opts);
            opts.cgb = params.cgb;
            if (params.title != NULL) {
                opts.title = params.title;
            } else {
                title_from_path(params.outfile, title, sizeof(title));
                opts.title = title;
            }
            cart_fix_header(rom, sizeof(rom), &opts);
        }
        if (errors == 0) {
            ret = write_file(params.outfile, rom, sizeof(rom));
        }
    }
    if (errors != 0) {
        fprintf(stderr, "%d error%s\n", errors, errors == 1 ? "" : "s");
    }

    parser_finish(&p);
    image_finish(&im);
    lexer_finish(&lx);

out:
    symtab_destroy(st);
    source_set_destroy(ss);
    free(params.incdirs);
    return ret;
}
