#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "image.h"
#include "lexer.h"
#include "parser.h"
#include "source.h"
#include "symtab.h"

typedef struct {
    const char *infile;
    const char *outfile;
    const char **incdirs;
    int nincdirs;
} params_t;

static void print_help(const char *argv0)
{
    fprintf(stderr, "Syntax: %s [options] -o <output.gb> <input.asm>\n", argv0);
    fprintf(stderr, "Options:\n");
    fprintf(stderr, "\t-o <file>  write the assembled ROM to <file>\n");
    fprintf(stderr, "\t-i <dir>   add <dir> to the INCLUDE search path\n");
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

    while ((opt = getopt(argc, argv, "o:i:h")) != -1) {
        switch (opt) {
            case 'o':
                params->outfile = optarg;
                break;
            case 'i':
                params->incdirs[params->nincdirs++] = optarg;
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

/* Write every section's bytes at its own address. */
static int write_output(image_t *im, const char *path)
{
    FILE *out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "cannot open output file '%s'\n", path);
        return -1;
    }
    for (section_t *s = im->sections; s != NULL; s = s->next) {
        if (fseek(out, section_base(s), SEEK_SET) != 0 ||
            (s->len > 0 && fwrite(s->data, 1, s->len, out) != s->len)) {
            fprintf(stderr, "cannot write section '%s'\n", s->name);
            fclose(out);
            return -1;
        }
    }
    fclose(out);
    return 0;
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
    lexer_push_source(&lx, src);
    image_init(&im, st);
    parser_init(&p, &lx, st, &im);

    int errors = parser_run(&p);
    errors += image_resolve(&im, &lx);

    if (errors == 0) {
        ret = write_output(&im, params.outfile);
    } else {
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
