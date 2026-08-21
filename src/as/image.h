#ifndef GBAS_IMAGE_H
#define GBAS_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include "expr.h"
#include "lexer.h"
#include "symtab.h"

/*
 * Sections and the ROM image.
 *
 * Instructions are emitted into a section as they are parsed. Any operand
 * that cannot be evaluated yet -- a forward label reference, most commonly --
 * leaves a hole plus a patch describing how to fill it. Once every symbol is
 * known and sections have been placed, image_resolve() evaluates each patch
 * and writes the bytes.
 *
 * Only ROM0 is supported for now, but sections carry a bank so that enabling
 * ROMX later is placement bookkeeping rather than a reshape.
 */

typedef enum {
    SECT_ROM0,
    SECT_ROMX,
    SECT_VRAM,
    SECT_SRAM,
    SECT_WRAM0,
    SECT_WRAMX,
    SECT_OAM,
    SECT_HRAM,
} sect_kind_t;

typedef struct section {
    struct section *next;
    char *name; /* owned */
    sect_kind_t kind;
    int bank;
    long org; /* -1 when the section floats */

    uint8_t *data;
    size_t len;
    size_t cap;

    const char *file; /* where it was declared */
    int line;
} section_t;

typedef enum {
    PATCH_U8,       /* one byte, 0..255 or -128..127 */
    PATCH_S8_PCREL, /* jr displacement, relative to the next instruction */
    PATCH_U16,      /* two bytes, little endian */
    PATCH_U32,      /* four bytes, little endian (dl) */
    PATCH_LDH,      /* one byte; accepts $FF00-$FFFF or $00-$FF */
    PATCH_BIT,      /* 3-bit index, ORed into the opcode at bit 3 */
    PATCH_RST,      /* rst target: one of $00,$08,...,$38 */
} patch_kind_t;

typedef struct patch {
    struct patch *next;
    section_t *sect;
    size_t offset; /* byte in sect->data to fill */
    patch_kind_t kind;
    expr_t *expr;       /* owned */
    size_t insn_offset; /* start of the instruction within the section */
    const char *file;
    int line;
    int col;
} patch_t;

typedef struct {
    section_t *sections; /* declaration order */
    section_t *last;
    section_t *cur;
    patch_t *patches;
    patch_t *patches_last;
    symtab_t *st;
    int nerrors;
} image_t;

void image_init(image_t *im, symtab_t *st);
void image_finish(image_t *im);

/*
 * Start a new section and make it current. `org` is -1 for a floating
 * section. Returns NULL on failure.
 */
section_t *image_new_section(image_t *im, const char *name, int namelen, sect_kind_t kind, int bank,
                             long org, const char *file, int line);

/*
 * Ensure a section exists to emit into, creating an implicit ROM0 one if the
 * source has not declared any yet. Returns NULL on failure.
 */
section_t *image_cur_section(image_t *im);

int image_emit_u8(image_t *im, uint8_t b);
int image_emit_u16(image_t *im, uint16_t v);
int image_emit_bytes(image_t *im, const uint8_t *b, size_t n);

/* Append `n` bytes of `fill`. */
int image_reserve(image_t *im, size_t n, uint8_t fill);

/* Address of the next byte to be emitted. Only meaningful once the current
 * section has an address; see image_offset() for the placement-independent
 * position. */
long image_pc(image_t *im);

/* Offset of the next byte within the current section. */
size_t image_offset(image_t *im);

/*
 * Emit a placeholder and record a patch to fill it later. `insn_offset` is
 * where the instruction starts within the current section; the absolute PC a
 * jr displacement needs is derived from it after placement, because a
 * floating section has no address while it is being parsed. Takes ownership
 * of `e`. Returns 0 on success.
 */
int image_emit_patch(image_t *im, patch_kind_t kind, expr_t *e, size_t insn_offset,
                     const char *file, int line, int col);

/*
 * Assign an address to every section: fixed ones where they ask to be, then
 * floating ones packed into the gaps. Reports overlaps and out-of-range
 * addresses. Returns the number of errors.
 */
int image_place(image_t *im, lexer_t *lx);

/* Copy every ROM section into `rom`. Call after image_place(). */
int image_write_rom(image_t *im, uint8_t *rom, size_t romlen, lexer_t *lx);

/* True when a section kind occupies ROM rather than RAM. */
int sect_kind_is_rom(sect_kind_t k);

/* Human-readable name, for diagnostics. */
const char *sect_kind_name(sect_kind_t k);

/* Evaluate every patch and write its bytes. Returns the number of errors. */
int image_resolve(image_t *im, lexer_t *lx);

/* Absolute address of a section's first byte. */
long section_base(const section_t *s);

#endif /* GBAS_IMAGE_H */
