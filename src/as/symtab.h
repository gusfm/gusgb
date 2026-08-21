#ifndef GBAS_SYMTAB_H
#define GBAS_SYMTAB_H

#include <stddef.h>

struct section; /* defined in image.h; NULL until sections exist */

typedef enum {
    SYM_LABEL,  /* an address: section + offset */
    SYM_CONST,  /* EQU / '=' / REDEF */
    SYM_STRING, /* EQUS */
    SYM_MACRO,  /* MACRO body */
} sym_kind_t;

typedef struct sym {
    struct sym *next; /* hash chain */
    char *name;       /* owned, NUL-terminated */
    sym_kind_t kind;

    int defined;     /* a reference may create a placeholder before definition */
    int redefinable; /* '=' and REDEF, as opposed to EQU */
    int exported;

    long value; /* SYM_CONST */

    struct section *sect; /* SYM_LABEL */
    long offset;

    char *text; /* SYM_STRING / SYM_MACRO body, owned */
    size_t text_len;

    const char *file; /* definition site, borrowed */
    int line;
} sym_t;

typedef struct symtab symtab_t;

symtab_t *symtab_create(void);
void symtab_destroy(symtab_t *st);

/* Look up a name slice. Returns NULL when absent. */
sym_t *symtab_lookup(symtab_t *st, const char *name, int len);

/* Look up, creating an undefined placeholder when absent. NULL on OOM. */
sym_t *symtab_intern(symtab_t *st, const char *name, int len);

/* Number of symbols, for tests and diagnostics. */
size_t symtab_count(const symtab_t *st);

/* Walk every symbol; cb returns non-zero to stop. */
void symtab_foreach(symtab_t *st, int (*cb)(sym_t *s, void *ud), void *ud);

#endif /* GBAS_SYMTAB_H */
