#ifndef GBAS_CART_H
#define GBAS_CART_H

#include <stddef.h>
#include <stdint.h>

/*
 * Cartridge header fixup, applied to a finished ROM image.
 *
 * Only the fields a boot ROM actually checks are written: the Nintendo logo
 * at $0104-$0133, the title, the size and type bytes, and both checksums.
 * Everything else -- the entry point at $0100-$0103 in particular -- comes
 * from the source, as it does with rgbfix.
 */

#define CART_HEADER_START 0x0104
#define CART_TITLE 0x0134
#define CART_HEADER_CHECKSUM 0x014d
#define CART_GLOBAL_CHECKSUM 0x014e

typedef struct {
    const char *title; /* truncated to 15 bytes; NULL leaves it blank */
    int cgb;           /* $80 dual-mode, $c0 CGB only, 0 for DMG */
    int sgb;
    int cart_type;
    int rom_size; /* size code: 0 = 32KB */
    int ram_size;
    int old_licensee;
    int country_code;
    int mask_rom;
} cart_opts_t;

void cart_opts_default(cart_opts_t *opts);

/*
 * Patch the header of `rom` in place. Returns 0 on success, -1 when the image
 * is too small to hold a header.
 */
int cart_fix_header(uint8_t *rom, size_t len, const cart_opts_t *opts);

/* The 48-byte Nintendo logo the boot ROM compares against. */
extern const uint8_t cart_logo[48];

#endif /* GBAS_CART_H */
