#include "source.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct source_set {
    source_t *sources; /* all loaded buffers, freed on destroy */
    char **incdirs;
    size_t nincdirs;
    size_t incdirs_cap;
};

source_set_t *source_set_create(void)
{
    source_set_t *ss = calloc(1, sizeof(*ss));
    return ss;
}

void source_set_destroy(source_set_t *ss)
{
    if (ss == NULL) {
        return;
    }
    source_t *s = ss->sources;
    while (s != NULL) {
        source_t *next = s->next;
        free(s->name);
        free(s->buf);
        free(s);
        s = next;
    }
    for (size_t i = 0; i < ss->nincdirs; ++i) {
        free(ss->incdirs[i]);
    }
    free(ss->incdirs);
    free(ss);
}

void source_add_incdir(source_set_t *ss, const char *dir)
{
    if (ss->nincdirs == ss->incdirs_cap) {
        size_t cap = ss->incdirs_cap == 0 ? 4 : ss->incdirs_cap * 2;
        char **p = realloc(ss->incdirs, cap * sizeof(*p));
        if (p == NULL) {
            return;
        }
        ss->incdirs = p;
        ss->incdirs_cap = cap;
    }
    ss->incdirs[ss->nincdirs] = strdup(dir);
    if (ss->incdirs[ss->nincdirs] != NULL) {
        ss->nincdirs++;
    }
}

static source_t *source_find(source_set_t *ss, const char *name)
{
    for (source_t *s = ss->sources; s != NULL; s = s->next) {
        if (strcmp(s->name, name) == 0) {
            return s;
        }
    }
    return NULL;
}

static source_t *source_insert(source_set_t *ss, char *name, char *buf, size_t len)
{
    source_t *s = calloc(1, sizeof(*s));
    if (s == NULL) {
        free(name);
        free(buf);
        return NULL;
    }
    s->name = name;
    s->buf = buf;
    s->len = len;
    s->next = ss->sources;
    ss->sources = s;
    return s;
}

source_t *source_add_string(source_set_t *ss, const char *name, const char *text, size_t len)
{
    char *dup_name = strdup(name);
    char *buf = malloc(len + 1);
    if (dup_name == NULL || buf == NULL) {
        free(dup_name);
        free(buf);
        return NULL;
    }
    memcpy(buf, text, len);
    buf[len] = '\0';
    return source_insert(ss, dup_name, buf, len);
}

/* Read a whole file into a NUL-terminated buffer. Returns NULL on failure. */
static char *read_whole_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char *buf = malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = '\0';
    *out_len = got;
    return buf;
}

/* Join `dir` and `file` into a freshly allocated path. */
static char *path_join(const char *dir, size_t dir_len, const char *file)
{
    size_t file_len = strlen(file);
    char *p = malloc(dir_len + 1 + file_len + 1);
    if (p == NULL) {
        return NULL;
    }
    memcpy(p, dir, dir_len);
    p[dir_len] = '/';
    memcpy(p + dir_len + 1, file, file_len + 1);
    return p;
}

/* Try one candidate path: return a loaded source, or NULL. Frees `path`. */
static source_t *try_load(source_set_t *ss, char *path)
{
    if (path == NULL) {
        return NULL;
    }
    source_t *cached = source_find(ss, path);
    if (cached != NULL) {
        free(path);
        return cached;
    }
    size_t len = 0;
    char *buf = read_whole_file(path, &len);
    if (buf == NULL) {
        free(path);
        return NULL;
    }
    return source_insert(ss, path, buf, len);
}

source_t *source_load(source_set_t *ss, const char *path, const char *relative_to)
{
    source_t *s;

    /* Absolute paths bypass the search path entirely. */
    if (path[0] == '/') {
        return try_load(ss, strdup(path));
    }

    /* 1. Relative to the including file's directory. */
    if (relative_to != NULL) {
        const char *slash = strrchr(relative_to, '/');
        if (slash != NULL) {
            s = try_load(ss, path_join(relative_to, (size_t)(slash - relative_to), path));
            if (s != NULL) {
                return s;
            }
        }
    }

    /* 2. Each -i directory, in the order given. */
    for (size_t i = 0; i < ss->nincdirs; ++i) {
        s = try_load(ss, path_join(ss->incdirs[i], strlen(ss->incdirs[i]), path));
        if (s != NULL) {
            return s;
        }
    }

    /* 3. The working directory. */
    return try_load(ss, strdup(path));
}

source_t *source_find_containing(source_set_t *ss, const char *p)
{
    for (source_t *s = ss->sources; s != NULL; s = s->next) {
        if (p >= s->buf && p <= s->buf + s->len) {
            return s;
        }
    }
    return NULL;
}
