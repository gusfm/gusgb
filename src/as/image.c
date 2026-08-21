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

size_t image_offset(image_t *im)
{
    section_t *s = image_cur_section(im);
    return s != NULL ? s->len : 0;
}

/* Bytes a patch of this kind occupies. */
static size_t patch_size(patch_kind_t kind)
{
    if (kind == PATCH_U32) {
        return 4;
    }
    return kind == PATCH_U16 ? 2 : 1;
}

int image_emit_patch(image_t *im, patch_kind_t kind, expr_t *e, size_t insn_offset,
                     const char *file, int line, int col)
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
    p->insn_offset = insn_offset;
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
static int label_addr(const sym_t *s, void *ud, long *out)
{
    (void)ud;
    *out = s->sect != NULL ? section_base(s->sect) + s->offset : s->offset;
    return 0;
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

static int write_patch(image_t *im, lexer_t *lx, patch_t *p, long v, long pc)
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

        case PATCH_U32:
            at[0] = (uint8_t)(v & 0xff);
            at[1] = (uint8_t)((v >> 8) & 0xff);
            at[2] = (uint8_t)((v >> 16) & 0xff);
            at[3] = (uint8_t)((v >> 24) & 0xff);
            return 0;

        case PATCH_S8_PCREL: {
            /* The displacement is measured from the following instruction. */
            long disp = v - (pc + 2);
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
        /* The section has an address by now, so the PC is knowable. */
        long pc = section_base(p->sect) + (long)p->insn_offset;
        expr_eval_init(&ev, im->st);
        ev.pc = pc;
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
        write_patch(im, lx, p, v, pc);
    }
    return im->nerrors;
}

/* ------------------------------------------------------------- placement */

/*
 * `float_start` is where an unpinned section may first be placed. For ROM0 it
 * is $0150 rather than $0000: everything below that is the RST and interrupt
 * vectors and the cartridge header, which a section has to ask for by address
 * rather than be given by accident -- and which the header fixup overwrites.
 */
/* clang-format off */
static const struct {
    long start;
    long end; /* inclusive */
    long float_start;
    const char *name;
} sect_range[] = {
    { 0x0000, 0x7fff, 0x0150, "ROM0"  },
    { 0x4000, 0x7fff, 0x4000, "ROMX"  },
    { 0x8000, 0x9fff, 0x8000, "VRAM"  },
    { 0xa000, 0xbfff, 0xa000, "SRAM"  },
    { 0xc000, 0xcfff, 0xc000, "WRAM0" },
    { 0xd000, 0xdfff, 0xd000, "WRAMX" },
    { 0xfe00, 0xfe9f, 0xfe00, "OAM"   },
    { 0xff80, 0xfffe, 0xff80, "HRAM"  },
};
/* clang-format on */

int sect_kind_is_rom(sect_kind_t k)
{
    return k == SECT_ROM0 || k == SECT_ROMX;
}

const char *sect_kind_name(sect_kind_t k)
{
    return sect_range[k].name;
}

static void section_error(image_t *im, lexer_t *lx, const section_t *s, const char *fmt, ...)
{
    va_list ap;
    char msg[256];
    tok_t t;

    im->nerrors++;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    memset(&t, 0, sizeof(t));
    t.type = TOK_NUM;
    t.sval = "";
    t.file = s->file;
    t.line = s->line;
    t.col = 1;
    lexer_error_at(lx, &t, "%s", msg);
}

/* Do [a,a+alen) and [b,b+blen) share a byte? */
static int overlaps(long a, size_t alen, long b, size_t blen)
{
    return a < b + (long)blen && b < a + (long)alen;
}

/*
 * Place every section of one kind: those with an explicit address first, then
 * the floating ones into the lowest gap that fits.
 */
static void place_kind(image_t *im, lexer_t *lx, sect_kind_t kind)
{
    long lo = sect_range[kind].start;
    long hi = sect_range[kind].end;

    /* Fixed sections: check the range, then check against each other. */
    for (section_t *s = im->sections; s != NULL; s = s->next) {
        if (s->kind != kind || s->org < 0) {
            continue;
        }
        if (s->org < lo || s->org + (long)s->len - 1 > hi) {
            section_error(im, lx, s, "section '%s' at $%04lx does not fit in %s ($%04lx-$%04lx)",
                          s->name, s->org, sect_kind_name(kind), lo, hi);
            continue;
        }
        for (section_t *o = im->sections; o != s; o = o->next) {
            if (o->kind != kind || o->org < 0) {
                continue;
            }
            if (overlaps(s->org, s->len, o->org, o->len)) {
                section_error(im, lx, s, "section '%s' at $%04lx overlaps section '%s' at $%04lx",
                              s->name, s->org, o->name, o->org);
                break;
            }
        }
    }

    /* Floating sections: first gap that fits, scanning upwards. */
    for (section_t *s = im->sections; s != NULL; s = s->next) {
        if (s->kind != kind || s->org >= 0) {
            continue;
        }
        long at = sect_range[kind].float_start;
        int placed = 0;
        while (at + (long)s->len - 1 <= hi) {
            long next = at;
            int clash = 0;
            for (section_t *o = im->sections; o != NULL; o = o->next) {
                if (o == s || o->kind != kind || o->org < 0) {
                    continue;
                }
                if (overlaps(at, s->len, o->org, o->len)) {
                    clash = 1;
                    if (o->org + (long)o->len > next) {
                        next = o->org + (long)o->len;
                    }
                }
            }
            if (!clash) {
                s->org = at;
                placed = 1;
                break;
            }
            at = next;
        }
        if (!placed) {
            section_error(im, lx, s, "no room for section '%s' (%zu bytes) in %s", s->name, s->len,
                          sect_kind_name(kind));
        }
    }
}

int image_place(image_t *im, lexer_t *lx)
{
    for (int k = SECT_ROM0; k <= SECT_HRAM; ++k) {
        place_kind(im, lx, (sect_kind_t)k);
    }
    return im->nerrors;
}

int image_write_rom(image_t *im, uint8_t *rom, size_t romlen, lexer_t *lx)
{
    for (section_t *s = im->sections; s != NULL; s = s->next) {
        if (!sect_kind_is_rom(s->kind) || s->len == 0) {
            continue;
        }
        if (s->org < 0 || (size_t)s->org + s->len > romlen) {
            section_error(im, lx, s, "section '%s' does not fit in a %zu byte ROM", s->name,
                          romlen);
            continue;
        }
        memcpy(rom + s->org, s->data, s->len);
    }
    return im->nerrors;
}
