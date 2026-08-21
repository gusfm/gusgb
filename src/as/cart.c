#include "cart.h"
#include <string.h>

/* clang-format off */
const uint8_t cart_logo[48] = {
    0xce, 0xed, 0x66, 0x66, 0xcc, 0x0d, 0x00, 0x0b, 0x03, 0x73, 0x00, 0x83,
    0x00, 0x0c, 0x00, 0x0d, 0x00, 0x08, 0x11, 0x1f, 0x88, 0x89, 0x00, 0x0e,
    0xdc, 0xcc, 0x6e, 0xe6, 0xdd, 0xdd, 0xd9, 0x99, 0xbb, 0xbb, 0x67, 0x63,
    0x6e, 0x0e, 0xec, 0xcc, 0xdd, 0xdc, 0x99, 0x9f, 0xbb, 0xb9, 0x33, 0x3e};
/* clang-format on */

void cart_opts_default(cart_opts_t *opts)
{
    memset(opts, 0, sizeof(*opts));
    opts->title = NULL;
    opts->cgb = 0;
    opts->sgb = 0;
    opts->cart_type = 0; /* ROM only */
    opts->rom_size = 0;  /* 32KB */
    opts->ram_size = 0;
    opts->old_licensee = 0x33; /* defer to the new licensee code */
    opts->country_code = 1;
    opts->mask_rom = 0;
}

/*
 * The boot ROM's check: x = 0; for $0134..$014C: x = x - byte - 1.
 * A mismatch here is what makes a cartridge refuse to start.
 */
static uint8_t header_checksum(const uint8_t *rom)
{
    uint8_t x = 0;
    for (int i = 0x0134; i <= 0x014c; ++i) {
        x = (uint8_t)(x - rom[i] - 1);
    }
    return x;
}

/* Sum of every byte in the ROM except the two checksum bytes themselves. */
static uint16_t global_checksum(const uint8_t *rom, size_t len)
{
    uint16_t sum = 0;
    for (size_t i = 0; i < len; ++i) {
        if (i == CART_GLOBAL_CHECKSUM || i == CART_GLOBAL_CHECKSUM + 1) {
            continue;
        }
        sum = (uint16_t)(sum + rom[i]);
    }
    return sum;
}

int cart_fix_header(uint8_t *rom, size_t len, const cart_opts_t *opts)
{
    if (len < 0x0150) {
        return -1;
    }

    memcpy(rom + CART_HEADER_START, cart_logo, sizeof(cart_logo));

    memset(rom + CART_TITLE, 0, 16);
    if (opts->title != NULL) {
        size_t n = strlen(opts->title);
        if (n > 15) {
            n = 15;
        }
        memcpy(rom + CART_TITLE, opts->title, n);
    }

    rom[0x0143] = (uint8_t)opts->cgb;
    rom[0x0144] = 0x00; /* new licensee code, high */
    rom[0x0145] = 0x00; /* new licensee code, low */
    rom[0x0146] = (uint8_t)opts->sgb;
    rom[0x0147] = (uint8_t)opts->cart_type;
    rom[0x0148] = (uint8_t)opts->rom_size;
    rom[0x0149] = (uint8_t)opts->ram_size;
    rom[0x014a] = (uint8_t)opts->country_code;
    rom[0x014b] = (uint8_t)opts->old_licensee;
    rom[0x014c] = (uint8_t)opts->mask_rom;

    rom[CART_HEADER_CHECKSUM] = header_checksum(rom);

    uint16_t sum = global_checksum(rom, len);
    rom[CART_GLOBAL_CHECKSUM] = (uint8_t)(sum >> 8);
    rom[CART_GLOBAL_CHECKSUM + 1] = (uint8_t)(sum & 0xff);
    return 0;
}
