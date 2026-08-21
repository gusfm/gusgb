#include "symtab.h"
#include <stdlib.h>
#include <string.h>

#define SYMTAB_BUCKETS 512

struct symtab {
    sym_t *buckets[SYMTAB_BUCKETS];
    size_t count;
};

/* FNV-1a over a name slice. */
static unsigned long hash_name(const char *s, int len)
{
    unsigned long h = 2166136261UL;
    for (int i = 0; i < len; ++i) {
        h ^= (unsigned char)s[i];
        h *= 16777619UL;
    }
    return h;
}

symtab_t *symtab_create(void)
{
    return calloc(1, sizeof(symtab_t));
}

void symtab_destroy(symtab_t *st)
{
    if (st == NULL) {
        return;
    }
    for (size_t i = 0; i < SYMTAB_BUCKETS; ++i) {
        sym_t *s = st->buckets[i];
        while (s != NULL) {
            sym_t *next = s->next;
            free(s->name);
            free(s->text);
            free(s);
            s = next;
        }
    }
    free(st);
}

sym_t *symtab_lookup(symtab_t *st, const char *name, int len)
{
    if (len <= 0) {
        return NULL;
    }
    size_t b = hash_name(name, len) % SYMTAB_BUCKETS;
    for (sym_t *s = st->buckets[b]; s != NULL; s = s->next) {
        /* Symbol names are case-sensitive, unlike keywords. */
        if ((int)strlen(s->name) == len && memcmp(s->name, name, (size_t)len) == 0) {
            return s;
        }
    }
    return NULL;
}

sym_t *symtab_intern(symtab_t *st, const char *name, int len)
{
    sym_t *s = symtab_lookup(st, name, len);
    if (s != NULL) {
        return s;
    }
    if (len <= 0) {
        return NULL;
    }
    s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->name = malloc((size_t)len + 1);
    if (s->name == NULL) {
        free(s);
        return NULL;
    }
    memcpy(s->name, name, (size_t)len);
    s->name[len] = '\0';
    s->kind = SYM_CONST;
    s->defined = 0;

    size_t b = hash_name(name, len) % SYMTAB_BUCKETS;
    s->next = st->buckets[b];
    st->buckets[b] = s;
    st->count++;
    return s;
}

size_t symtab_count(const symtab_t *st)
{
    return st->count;
}

void symtab_foreach(symtab_t *st, int (*cb)(sym_t *s, void *ud), void *ud)
{
    for (size_t i = 0; i < SYMTAB_BUCKETS; ++i) {
        for (sym_t *s = st->buckets[i]; s != NULL; s = s->next) {
            if (cb(s, ud) != 0) {
                return;
            }
        }
    }
}
