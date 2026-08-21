#include "image.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void image_init(image_t *im, symtab_t *st)
{
    memset(im, 0, sizeof(*im));
    im->st = st;
}

void image_finish(image_t *im)
{
    section_t *s = im->sections;
    while (s != NULL) {
        section_t *next = s->next;
        free(s->name);
        free(s->data);
        free(s);
        s = next;
    }
    patch_t *p = im->patches;
    while (p != NULL) {
        patch_t *next = p->next;
        expr_destroy(p->expr);
        free(p);
        p = next;
    }
    memset(im, 0, sizeof(*im));
}

long section_base(const section_t *s)
{
    return s->org >= 0 ? s->org : 0;
}

section_t *image_new_section(image_t *im, const char *name, int namelen, sect_kind_t kind, int bank,
                             long org, const char *file, int line)
{
    section_t *s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->name = malloc((size_t)namelen + 1);
    if (s->name == NULL) {
        free(s);
        return NULL;
    }
    memcpy(s->name, name, (size_t)namelen);
    s->name[namelen] = '\0';
    s->kind = kind;
    s->bank = bank;
    s->org = org;
    s->file = file;
    s->line = line;

    if (im->last != NULL) {
        im->last->next = s;
    } else {
        im->sections = s;
    }
    im->last = s;
    im->cur = s;
    return s;
}

section_t *image_cur_section(image_t *im)
{
    if (im->cur != NULL) {
        return im->cur;
    }
    /*
     * Emitting without a SECTION is an error in rgbasm, but tests and simple
     * sources benefit from an implicit ROM0 section at address 0.
     */
    return image_new_section(im, "implicit", 8, SECT_ROM0, 0, 0, NULL, 0);
}

static int section_grow(section_t *s, size_t need)
{
    if (s->len + need <= s->cap) {
        return 0;
    }
    size_t cap = s->cap == 0 ? 64 : s->cap;
    while (cap < s->len + need) {
        cap *= 2;
    }
    uint8_t *p = realloc(s->data, cap);
    if (p == NULL) {
        return -1;
    }
    s->data = p;
    s->cap = cap;
    return 0;
}

int image_emit_bytes(image_t *im, const uint8_t *b, size_t n)
{
    section_t *s = image_cur_section(im);
    if (s == NULL || section_grow(s, n) != 0) {
        return -1;
    }
    memcpy(s->data + s->len, b, n);
    s->len += n;
    return 0;
}

int image_emit_u8(image_t *im, uint8_t b)
{
    return image_emit_bytes(im, &b, 1);
}

int image_emit_u16(image_t *im, uint16_t v)
{
    uint8_t b[2] = {(uint8_t)(v & 0xff), (uint8_t)(v >> 8)};
    return image_emit_bytes(im, b, 2);
}

int image_reserve(image_t *im, size_t n, uint8_t fill)
{
    section_t *s = image_cur_section(im);
    if (s == NULL || section_grow(s, n) != 0) {
        return -1;
    }
    memset(s->data + s->len, fill, n);
    s->len += n;
    return 0;
}

long image_pc(image_t *im)
{
    section_t *s = image_cur_section(im);
    if (s == NULL) {
        return 0;
    }
    return section_base(s) + (long)s->len;
}

/* Bytes a patch of this kind occupies. */
static size_t patch_size(patch_kind_t kind)
{
    return kind == PATCH_U16 ? 2 : 1;
}

int image_emit_patch(image_t *im, patch_kind_t kind, expr_t *e, long pc, const char *file, int line,
                     int col)
{
    section_t *s = image_cur_section(im);
    if (s == NULL) {
        expr_destroy(e);
        return -1;
    }
    patch_t *p = calloc(1, sizeof(*p));
    if (p == NULL) {
        expr_destroy(e);
        return -1;
    }
    p->sect = s;
    p->offset = s->len;
    p->kind = kind;
    p->expr = e;
    p->pc = pc;
    p->file = file;
    p->line = line;
    p->col = col;

    /*
     * PATCH_BIT and PATCH_RST fold into the opcode byte that was already
     * emitted, so they patch backwards rather than reserving space.
     */
    if (kind == PATCH_BIT || kind == PATCH_RST) {
        p->offset = s->len - 1;
    } else if (image_reserve(im, patch_size(kind), 0) != 0) {
        expr_destroy(e);
        free(p);
        return -1;
    }

    if (im->patches_last != NULL) {
        im->patches_last->next = p;
    } else {
        im->patches = p;
    }
    im->patches_last = p;
    return 0;
}

/* ------------------------------------------------------------ resolution */

/* Absolute address of a label symbol, once its section is placed. */
static long label_addr(const sym_t *s, void *ud)
{
    (void)ud;
    if (s->sect != NULL) {
        return section_base(s->sect) + s->offset;
    }
    return s->offset;
}

static void patch_error(image_t *im, lexer_t *lx, const patch_t *p, const char *fmt, ...)
{
    im->nerrors++;
    va_list ap;
    va_start(ap, fmt);
    /* Reuse the lexer's caret rendering by faking a token at the patch site. */
    tok_t t;
    memset(&t, 0, sizeof(t));
    t.type = TOK_NUM;
    t.sval = "";
    t.len = 0;
    t.line = p->line;
    t.col = p->col;
    t.file = p->file;
    char msg[256];
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    lexer_error_at(lx, &t, "%s", msg);
}

static int write_patch(image_t *im, lexer_t *lx, patch_t *p, long v)
{
    uint8_t *at = p->sect->data + p->offset;

    switch (p->kind) {
        case PATCH_U8:
            if (v < -128 || v > 255) {
                patch_error(im, lx, p, "value $%lx does not fit in 8 bits", v);
                return -1;
            }
            at[0] = (uint8_t)(v & 0xff);
            return 0;

        case PATCH_U16:
            if (v < -32768 || v > 65535) {
                patch_error(im, lx, p, "value $%lx does not fit in 16 bits", v);
                return -1;
            }
            at[0] = (uint8_t)(v & 0xff);
            at[1] = (uint8_t)((v >> 8) & 0xff);
            return 0;

        case PATCH_S8_PCREL: {
            /* The displacement is measured from the following instruction. */
            long disp = v - (p->pc + 2);
            if (disp < -128 || disp > 127) {
                patch_error(im, lx, p, "jump target is %ld bytes away, out of range for jr", disp);
                return -1;
            }
            at[0] = (uint8_t)(disp & 0xff);
            return 0;
        }

        case PATCH_LDH:
            /* rgbasm accepts either the full $FFxx address or just the low byte. */
            if (v >= 0xff00 && v <= 0xffff) {
                v &= 0xff;
            } else if (v < 0 || v > 0xff) {
                patch_error(im, lx, p, "value $%lx is not in $FF00-$FFFF or $00-$FF", v);
                return -1;
            }
            at[0] = (uint8_t)v;
            return 0;

        case PATCH_BIT:
            if (v < 0 || v > 7) {
                patch_error(im, lx, p, "bit index %ld is not in 0-7", v);
                return -1;
            }
            at[0] |= (uint8_t)(v << 3);
            return 0;

        case PATCH_RST:
            if (v < 0 || v > 0x38 || (v & 0x07) != 0) {
                patch_error(im, lx, p, "rst target $%lx is not one of $00,$08,...,$38", v);
                return -1;
            }
            at[0] |= (uint8_t)v;
            return 0;
    }
    return -1;
}

int image_resolve(image_t *im, lexer_t *lx)
{
    for (patch_t *p = im->patches; p != NULL; p = p->next) {
        expr_eval_t ev;
        expr_eval_init(&ev, im->st);
        ev.pc = p->pc;
        ev.pc_valid = 1;
        ev.label_addr = label_addr;

        long v = 0;
        expr_status_t st = expr_eval(p->expr, &ev, &v);
        if (st == EXPR_UNDEFINED) {
            patch_error(im, lx, p, "undefined symbol '%s'", ev.undef_name);
            continue;
        }
        if (st != EXPR_OK) {
            patch_error(im, lx, p, "%s", expr_strerror(st));
            continue;
        }
        write_patch(im, lx, p, v);
    }
    return im->nerrors;
}
