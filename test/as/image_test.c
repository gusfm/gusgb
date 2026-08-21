#include <stdint.h>
#include <string.h>
#include "as/cart.h"
#include "asm.h"
#include "ut.h"

#define ROM_SIZE 0x8000

void image_test(void);

static uint8_t rom[ROM_SIZE];

/* Address a label resolved to. */
static int addr_is(const char *src, const char *name, long want)
{
    long got = 0;
    if (asm_symbol_addr(src, name, &got) != 0) {
        printf("    assembling for '%s' failed\n", name);
        return -1;
    }
    if (got != want) {
        printf("    '%s': expected $%04lx, got $%04lx\n", name, want, got);
        return -1;
    }
    return 0;
}

static int fixed_section_test(void)
{
    /* A pinned section puts its bytes exactly where it asks. */
    ASSERT(asm_rom("SECTION \"A\", ROM0[$150]\n"
                   "    nop\n"
                   "    halt\n",
                   0, rom, sizeof(rom)) == 0);
    ASSERT(rom[0x150] == 0x00);
    ASSERT(rom[0x151] == 0x76);
    /* Everything else stays as padding. */
    ASSERT(rom[0x14f] == 0x00);
    ASSERT(rom[0x152] == 0x00);

    ASSERT(addr_is("SECTION \"A\", ROM0[$1234]\n"
                   "Here:\n"
                   "    nop\n",
                   "Here", 0x1234) == 0);
    return 0;
}

static int floating_section_test(void)
{
    /*
     * An unpinned ROM0 section is placed from $0150 upward, never over the
     * vectors or the cartridge header.
     */
    ASSERT(addr_is("SECTION \"F\", ROM0\n"
                   "Floats:\n"
                   "    nop\n",
                   "Floats", 0x150) == 0);

    /* A second floating section is packed after the first. */
    ASSERT(addr_is("SECTION \"F1\", ROM0\n"
                   "    ds 4\n"
                   "SECTION \"F2\", ROM0\n"
                   "Second:\n"
                   "    nop\n",
                   "Second", 0x154) == 0);

    /* Floating sections route around pinned ones. */
    ASSERT(addr_is("SECTION \"Pinned\", ROM0[$150]\n"
                   "    ds 16\n"
                   "SECTION \"Float\", ROM0\n"
                   "After:\n"
                   "    nop\n",
                   "After", 0x160) == 0);
    return 0;
}

static int overlap_test(void)
{
    /* Two pinned sections claiming the same bytes is an error. */
    ASSERT(asm_rom("SECTION \"A\", ROM0[$150]\n"
                   "    ds 16\n"
                   "SECTION \"B\", ROM0[$155]\n"
                   "    ds 4\n",
                   1, rom, sizeof(rom)) > 0);

    /* Touching but not overlapping is fine. */
    ASSERT(asm_rom("SECTION \"A\", ROM0[$150]\n"
                   "    ds 16\n"
                   "SECTION \"B\", ROM0[$160]\n"
                   "    ds 4\n",
                   0, rom, sizeof(rom)) == 0);
    return 0;
}

static int ram_section_test(void)
{
    /* A WRAM0 section allocates addresses but contributes no ROM bytes. */
    ASSERT(addr_is("SECTION \"V\", WRAM0\n"
                   "wCounter:\n"
                   "    ds 1\n"
                   "wBuffer:\n"
                   "    ds 16\n",
                   "wBuffer", 0xc001) == 0);

    ASSERT(addr_is("SECTION \"H\", HRAM\n"
                   "hFast:\n"
                   "    ds 1\n",
                   "hFast", 0xff80) == 0);

    /* RAM holds no initialised data, so db there is an error. */
    ASSERT(asm_rom("SECTION \"V\", WRAM0\n"
                   "    db 1, 2\n",
                   1, rom, sizeof(rom)) > 0);

    /* A RAM section leaves the ROM untouched. */
    ASSERT(asm_rom("SECTION \"V\", WRAM0\n"
                   "wThing:\n"
                   "    ds 8\n",
                   0, rom, sizeof(rom)) == 0);
    for (size_t i = 0; i < ROM_SIZE; ++i) {
        ASSERT(rom[i] == 0x00);
    }
    return 0;
}

static int romx_rejected_test(void)
{
    /* Banking is out of scope for a 32KB ROM, and says so. */
    ASSERT(asm_rom("SECTION \"X\", ROMX\n"
                   "    nop\n",
                   1, rom, sizeof(rom)) > 0);
    ASSERT(asm_rom("SECTION \"X\", ROM0, BANK[2]\n"
                   "    nop\n",
                   1, rom, sizeof(rom)) > 0);
    /* Bank 0 is accepted, since that is where everything already is. */
    ASSERT(asm_rom("SECTION \"X\", ROM0[$150], BANK[0]\n"
                   "    nop\n",
                   0, rom, sizeof(rom)) == 0);
    return 0;
}

static int out_of_range_test(void)
{
    /* A ROM0 section cannot start past the end of a 32KB ROM. */
    ASSERT(asm_rom("SECTION \"A\", ROM0[$9000]\n"
                   "    nop\n",
                   1, rom, sizeof(rom)) > 0);
    /* Nor can it run off the end. */
    ASSERT(asm_rom("SECTION \"A\", ROM0[$7ffe]\n"
                   "    ds 8\n",
                   1, rom, sizeof(rom)) > 0);
    return 0;
}

static int header_pad_test(void)
{
    /* The `ds $150 - @, 0` idiom depends on @ inside a pinned section. */
    ASSERT(asm_rom("SECTION \"Header\", ROM0[$100]\n"
                   "    nop\n"
                   "    jp Start\n"
                   "    ds $150 - @, 0\n"
                   "SECTION \"Main\", ROM0[$150]\n"
                   "Start:\n"
                   "    halt\n",
                   0, rom, sizeof(rom)) == 0);
    ASSERT(rom[0x100] == 0x00);
    ASSERT(rom[0x101] == 0xc3);
    ASSERT(rom[0x102] == 0x50);
    ASSERT(rom[0x103] == 0x01);
    ASSERT(rom[0x150] == 0x76);
    return 0;
}

static int cart_header_test(void)
{
    cart_opts_t opts;

    memset(rom, 0, sizeof(rom));
    cart_opts_default(&opts);
    opts.title = "TESTROM";
    ASSERT(cart_fix_header(rom, sizeof(rom), &opts) == 0);

    /* The boot ROM compares these 48 bytes and refuses to start on a mismatch. */
    ASSERT(memcmp(rom + 0x104, cart_logo, sizeof(cart_logo)) == 0);
    ASSERT(memcmp(rom + 0x134, "TESTROM", 7) == 0);
    ASSERT(rom[0x143] == 0x00); /* the byte after a 15-char title is the CGB flag */

    /* Recompute the header checksum independently of cart.c. */
    uint8_t x = 0;
    for (int i = 0x134; i <= 0x14c; ++i) {
        x = (uint8_t)(x - rom[i] - 1);
    }
    ASSERT(rom[0x14d] == x);

    /* And the global checksum, which skips its own two bytes. */
    uint16_t sum = 0;
    for (size_t i = 0; i < sizeof(rom); ++i) {
        if (i == 0x14e || i == 0x14f) {
            continue;
        }
        sum = (uint16_t)(sum + rom[i]);
    }
    ASSERT(rom[0x14e] == (uint8_t)(sum >> 8));
    ASSERT(rom[0x14f] == (uint8_t)(sum & 0xff));

    /* A title longer than the field is truncated, not overflowed. */
    opts.title = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    ASSERT(cart_fix_header(rom, sizeof(rom), &opts) == 0);
    ASSERT(memcmp(rom + 0x134, "ABCDEFGHIJKLMNO", 15) == 0);
    ASSERT(rom[0x143] == 0x00);
    return 0;
}

static int cross_section_test(void)
{
    /* A reference from one section to a label in another still resolves. */
    ASSERT(asm_rom("SECTION \"Code\", ROM0[$150]\n"
                   "    jp Target\n"
                   "SECTION \"Other\", ROM0[$200]\n"
                   "Target:\n"
                   "    halt\n",
                   0, rom, sizeof(rom)) == 0);
    ASSERT(rom[0x150] == 0xc3);
    ASSERT(rom[0x151] == 0x00);
    ASSERT(rom[0x152] == 0x02);
    ASSERT(rom[0x200] == 0x76);
    return 0;
}

static int jr_across_placement_test(void)
{
    /*
     * A jr displacement is computed from the section's final address, so it
     * must be right even when the section floats.
     */
    ASSERT(asm_rom("SECTION \"F\", ROM0\n"
                   "Loop:\n"
                   "    nop\n"
                   "    jr Loop\n",
                   0, rom, sizeof(rom)) == 0);
    ASSERT(rom[0x150] == 0x00);
    ASSERT(rom[0x151] == 0x18);
    ASSERT(rom[0x152] == 0xfd); /* $150 - ($151 + 2) = -3 */
    return 0;
}

void image_test(void)
{
    ut_run(fixed_section_test);
    ut_run(floating_section_test);
    ut_run(overlap_test);
    ut_run(ram_section_test);
    ut_run(romx_rejected_test);
    ut_run(out_of_range_test);
    ut_run(header_pad_test);
    ut_run(cart_header_test);
    ut_run(cross_section_test);
    ut_run(jr_across_placement_test);
}
