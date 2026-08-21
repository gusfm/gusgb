#include "asm.h"
#include "ut.h"

/*
 * Instruction encoding tests, carried over from the pre-rewrite suite and
 * translated to RGBDS syntax: (hl) became [hl], ld a,($ff00+n) became
 * ldh a,[n], and jr targets are now addresses rather than raw displacements.
 */

void insn_test(void);

static int adc_test(void)
{
    ASSERT(insn_is("adc a, b", 0x88) == 0);
    ASSERT(insn_is("adc a, c", 0x89) == 0);
    ASSERT(insn_is("adc a, d", 0x8a) == 0);
    ASSERT(insn_is("adc a, e", 0x8b) == 0);
    ASSERT(insn_is("adc a, h", 0x8c) == 0);
    ASSERT(insn_is("adc a, l", 0x8d) == 0);
    ASSERT(insn_is("adc a, [hl]", 0x8e) == 0);
    ASSERT(insn_is("adc a, a", 0x8f) == 0);
    ASSERT(insn_is("adc a, 0", 0xce) == 0);
    ASSERT(insn_is("adc a, 16", 0x10ce) == 0);
    ASSERT(insn_is("adc a, $ff", 0xffce) == 0);
    ASSERT(insn_err("adc a, $100") == 0);
    ASSERT(insn_err("adc a, 256") == 0);
    ASSERT(insn_err("adc a, x") == 0);
    ASSERT(insn_err("adc a, [bc]") == 0);
    ASSERT(insn_err("adc b, a") == 0);
    return 0;
}

static int add_test(void)
{
    ASSERT(insn_is("add a, b", 0x80) == 0);
    ASSERT(insn_is("add a, c", 0x81) == 0);
    ASSERT(insn_is("add a, d", 0x82) == 0);
    ASSERT(insn_is("add a, e", 0x83) == 0);
    ASSERT(insn_is("add a, h", 0x84) == 0);
    ASSERT(insn_is("add a, l", 0x85) == 0);
    ASSERT(insn_is("add a, [hl]", 0x86) == 0);
    ASSERT(insn_is("add a, a", 0x87) == 0);
    ASSERT(insn_is("add a, 0", 0xc6) == 0);
    ASSERT(insn_is("add a, 16", 0x10c6) == 0);
    ASSERT(insn_is("add a, $ff", 0xffc6) == 0);
    ASSERT(insn_err("add a, $100") == 0);
    ASSERT(insn_err("add a, 256") == 0);
    ASSERT(insn_err("add a, x") == 0);
    ASSERT(insn_err("add a, [bc]") == 0);
    ASSERT(insn_err("add b, a") == 0);
    ASSERT(insn_is("add hl, bc", 0x09) == 0);
    ASSERT(insn_is("add hl, de", 0x19) == 0);
    ASSERT(insn_is("add hl, hl", 0x29) == 0);
    ASSERT(insn_is("add hl, sp", 0x39) == 0);
    ASSERT(insn_err("add hl, af") == 0);
    ASSERT(insn_err("add hl, 10") == 0);
    ASSERT(insn_is("add sp, 16", 0x10e8) == 0);
    ASSERT(insn_is("add sp, $ff", 0xffe8) == 0);
    ASSERT(insn_err("add sp, $100") == 0);
    ASSERT(insn_err("add sp, 256") == 0);
    return 0;
}

static int and_test(void)
{
    ASSERT(insn_is("and b", 0xa0) == 0);
    ASSERT(insn_is("and c", 0xa1) == 0);
    ASSERT(insn_is("and d", 0xa2) == 0);
    ASSERT(insn_is("and e", 0xa3) == 0);
    ASSERT(insn_is("and h", 0xa4) == 0);
    ASSERT(insn_is("and l", 0xa5) == 0);
    ASSERT(insn_is("and [hl]", 0xa6) == 0);
    ASSERT(insn_is("and a", 0xa7) == 0);
    ASSERT(insn_is("and 0", 0xe6) == 0);
    ASSERT(insn_is("and 16", 0x10e6) == 0);
    ASSERT(insn_is("and $ff", 0xffe6) == 0);
    ASSERT(insn_err("and $100") == 0);
    ASSERT(insn_err("and 256") == 0);
    ASSERT(insn_err("and x") == 0);
    ASSERT(insn_err("and [bc]") == 0);
    return 0;
}

static int bit_test(void)
{
    ASSERT(insn_is("bit 0, b", 0x40cb) == 0);
    ASSERT(insn_is("bit 0, c", 0x41cb) == 0);
    ASSERT(insn_is("bit 0, d", 0x42cb) == 0);
    ASSERT(insn_is("bit 0, e", 0x43cb) == 0);
    ASSERT(insn_is("bit 0, h", 0x44cb) == 0);
    ASSERT(insn_is("bit 0, l", 0x45cb) == 0);
    ASSERT(insn_is("bit 0, [hl]", 0x46cb) == 0);
    ASSERT(insn_is("bit 0, a", 0x47cb) == 0);
    ASSERT(insn_is("bit 1, b", 0x48cb) == 0);
    ASSERT(insn_is("bit 1, c", 0x49cb) == 0);
    ASSERT(insn_is("bit 1, d", 0x4acb) == 0);
    ASSERT(insn_is("bit 1, e", 0x4bcb) == 0);
    ASSERT(insn_is("bit 1, h", 0x4ccb) == 0);
    ASSERT(insn_is("bit 1, l", 0x4dcb) == 0);
    ASSERT(insn_is("bit 1, [hl]", 0x4ecb) == 0);
    ASSERT(insn_is("bit 1, a", 0x4fcb) == 0);
    ASSERT(insn_is("bit 2, b", 0x50cb) == 0);
    ASSERT(insn_is("bit 2, c", 0x51cb) == 0);
    ASSERT(insn_is("bit 2, d", 0x52cb) == 0);
    ASSERT(insn_is("bit 2, e", 0x53cb) == 0);
    ASSERT(insn_is("bit 2, h", 0x54cb) == 0);
    ASSERT(insn_is("bit 2, l", 0x55cb) == 0);
    ASSERT(insn_is("bit 2, [hl]", 0x56cb) == 0);
    ASSERT(insn_is("bit 2, a", 0x57cb) == 0);
    ASSERT(insn_is("bit 3, b", 0x58cb) == 0);
    ASSERT(insn_is("bit 3, c", 0x59cb) == 0);
    ASSERT(insn_is("bit 3, d", 0x5acb) == 0);
    ASSERT(insn_is("bit 3, e", 0x5bcb) == 0);
    ASSERT(insn_is("bit 3, h", 0x5ccb) == 0);
    ASSERT(insn_is("bit 3, l", 0x5dcb) == 0);
    ASSERT(insn_is("bit 3, [hl]", 0x5ecb) == 0);
    ASSERT(insn_is("bit 3, a", 0x5fcb) == 0);
    ASSERT(insn_is("bit 4, b", 0x60cb) == 0);
    ASSERT(insn_is("bit 4, c", 0x61cb) == 0);
    ASSERT(insn_is("bit 4, d", 0x62cb) == 0);
    ASSERT(insn_is("bit 4, e", 0x63cb) == 0);
    ASSERT(insn_is("bit 4, h", 0x64cb) == 0);
    ASSERT(insn_is("bit 4, l", 0x65cb) == 0);
    ASSERT(insn_is("bit 4, [hl]", 0x66cb) == 0);
    ASSERT(insn_is("bit 4, a", 0x67cb) == 0);
    ASSERT(insn_is("bit 5, b", 0x68cb) == 0);
    ASSERT(insn_is("bit 5, c", 0x69cb) == 0);
    ASSERT(insn_is("bit 5, d", 0x6acb) == 0);
    ASSERT(insn_is("bit 5, e", 0x6bcb) == 0);
    ASSERT(insn_is("bit 5, h", 0x6ccb) == 0);
    ASSERT(insn_is("bit 5, l", 0x6dcb) == 0);
    ASSERT(insn_is("bit 5, [hl]", 0x6ecb) == 0);
    ASSERT(insn_is("bit 5, a", 0x6fcb) == 0);
    ASSERT(insn_is("bit 6, b", 0x70cb) == 0);
    ASSERT(insn_is("bit 6, c", 0x71cb) == 0);
    ASSERT(insn_is("bit 6, d", 0x72cb) == 0);
    ASSERT(insn_is("bit 6, e", 0x73cb) == 0);
    ASSERT(insn_is("bit 6, h", 0x74cb) == 0);
    ASSERT(insn_is("bit 6, l", 0x75cb) == 0);
    ASSERT(insn_is("bit 6, [hl]", 0x76cb) == 0);
    ASSERT(insn_is("bit 6, a", 0x77cb) == 0);
    ASSERT(insn_is("bit 7, b", 0x78cb) == 0);
    ASSERT(insn_is("bit 7, c", 0x79cb) == 0);
    ASSERT(insn_is("bit 7, d", 0x7acb) == 0);
    ASSERT(insn_is("bit 7, e", 0x7bcb) == 0);
    ASSERT(insn_is("bit 7, h", 0x7ccb) == 0);
    ASSERT(insn_is("bit 7, l", 0x7dcb) == 0);
    ASSERT(insn_is("bit 7, [hl]", 0x7ecb) == 0);
    ASSERT(insn_is("bit 7, a", 0x7fcb) == 0);
    ASSERT(insn_err("bit 8, b") == 0);
    return 0;
}

static int call_test(void)
{
    ASSERT(insn_is("call nz, 256", 0x100c4) == 0);
    ASSERT(insn_is("call nz, $ffff", 0xffffc4) == 0);
    ASSERT(insn_err("call nz, $10000") == 0);
    ASSERT(insn_is("call z, 256", 0x100cc) == 0);
    ASSERT(insn_is("call z, $ffff", 0xffffcc) == 0);
    ASSERT(insn_err("call z, $10000") == 0);
    ASSERT(insn_is("call 256", 0x100cd) == 0);
    ASSERT(insn_is("call $ffff", 0xffffcd) == 0);
    ASSERT(insn_err("call $10000") == 0);
    ASSERT(insn_is("call nc, 256", 0x100d4) == 0);
    ASSERT(insn_is("call nc, $ffff", 0xffffd4) == 0);
    ASSERT(insn_err("call nc, $10000") == 0);
    ASSERT(insn_is("call c, 256", 0x100dc) == 0);
    ASSERT(insn_is("call c, $ffff", 0xffffdc) == 0);
    ASSERT(insn_err("call c, $10000") == 0);
    return 0;
}

static int cp_test(void)
{
    ASSERT(insn_is("cp a, b", 0xb8) == 0);
    ASSERT(insn_is("cp a, c", 0xb9) == 0);
    ASSERT(insn_is("cp a, d", 0xba) == 0);
    ASSERT(insn_is("cp a, e", 0xbb) == 0);
    ASSERT(insn_is("cp a, h", 0xbc) == 0);
    ASSERT(insn_is("cp a, l", 0xbd) == 0);
    ASSERT(insn_is("cp a, [hl]", 0xbe) == 0);
    ASSERT(insn_is("cp a, a", 0xbf) == 0);
    ASSERT(insn_is("cp a, 0", 0xfe) == 0);
    ASSERT(insn_is("cp a, 16", 0x10fe) == 0);
    ASSERT(insn_is("cp a, $ff", 0xfffe) == 0);
    ASSERT(insn_err("cp a, $100") == 0);
    ASSERT(insn_err("cp a, 256") == 0);
    ASSERT(insn_err("cp a, x") == 0);
    ASSERT(insn_err("cp a, [bc]") == 0);
    ASSERT(insn_is("cp b", 0xb8) == 0); /* rgbasm allows the one-operand form */
    return 0;
}

static int db_test(void)
{
    ASSERT(insn_is("db $00", 0x00) == 0);
    ASSERT(insn_is("db $01", 0x01) == 0);
    ASSERT(insn_is("db $ff", 0xff) == 0);
    ASSERT(insn_is("db $01, $02, $03, $04", 0x04030201) == 0);
    ASSERT(insn_err("db $01, ") == 0);
    ASSERT(insn_is("db \"test string 1234 !@#$%^&*()_+\"", 0x74736574) == 0);
    ASSERT(insn_is("db $01, \"test\"", 0x73657401) == 0);
    ASSERT(insn_is("db \"tes\", $01", 0x01736574) == 0);
    ASSERT(insn_err("db \"tes") == 0);
    return 0;
}

static int dec_test(void)
{
    ASSERT(insn_is("dec b", 0x05) == 0);
    ASSERT(insn_is("dec bc", 0x0b) == 0);
    ASSERT(insn_is("dec c", 0x0d) == 0);
    ASSERT(insn_is("dec d", 0x15) == 0);
    ASSERT(insn_is("dec de", 0x1b) == 0);
    ASSERT(insn_is("dec e", 0x1d) == 0);
    ASSERT(insn_is("dec h", 0x25) == 0);
    ASSERT(insn_is("dec hl", 0x2b) == 0);
    ASSERT(insn_is("dec l", 0x2d) == 0);
    ASSERT(insn_is("dec [hl]", 0x35) == 0);
    ASSERT(insn_is("dec sp", 0x3b) == 0);
    ASSERT(insn_is("dec a", 0x3d) == 0);
    ASSERT(insn_err("dec [bc]") == 0);
    return 0;
}

static int inc_test(void)
{
    ASSERT(insn_is("inc bc", 0x03) == 0);
    ASSERT(insn_is("inc b", 0x04) == 0);
    ASSERT(insn_is("inc c", 0x0c) == 0);
    ASSERT(insn_is("inc de", 0x13) == 0);
    ASSERT(insn_is("inc d", 0x14) == 0);
    ASSERT(insn_is("inc e", 0x1c) == 0);
    ASSERT(insn_is("inc hl", 0x23) == 0);
    ASSERT(insn_is("inc h", 0x24) == 0);
    ASSERT(insn_is("inc l", 0x2c) == 0);
    ASSERT(insn_is("inc sp", 0x33) == 0);
    ASSERT(insn_is("inc [hl]", 0x34) == 0);
    ASSERT(insn_is("inc a", 0x3c) == 0);
    ASSERT(insn_err("inc [bc]") == 0);
    return 0;
}

static int jp_test(void)
{
    ASSERT(insn_is("jp nz, 256", 0x100c2) == 0);
    ASSERT(insn_is("jp nz, $ffff", 0xffffc2) == 0);
    ASSERT(insn_err("jp nz, $10000") == 0);
    ASSERT(insn_is("jp 256", 0x100c3) == 0);
    ASSERT(insn_is("jp $ffff", 0xffffc3) == 0);
    ASSERT(insn_err("jp $10000") == 0);
    ASSERT(insn_is("jp z, 256", 0x100ca) == 0);
    ASSERT(insn_is("jp z, $ffff", 0xffffca) == 0);
    ASSERT(insn_err("jp z, $10000") == 0);
    ASSERT(insn_is("jp nc, 256", 0x100d2) == 0);
    ASSERT(insn_is("jp nc, $ffff", 0xffffd2) == 0);
    ASSERT(insn_err("jp nc, $10000") == 0);
    ASSERT(insn_is("jp c, 256", 0x100da) == 0);
    ASSERT(insn_is("jp c, $ffff", 0xffffda) == 0);
    ASSERT(insn_err("jp c, $10000") == 0);
    ASSERT(insn_is("jp hl", 0xe9) == 0);
    return 0;
}

static int jr_test(void)
{
    ASSERT(insn_is("jr 16", 0xe18) == 0);
    ASSERT(insn_is("jr -1", 0xfd18) == 0);
    ASSERT(insn_err("jr $100") == 0);
    ASSERT(insn_is("jr nz, 16", 0xe20) == 0);
    ASSERT(insn_is("jr nz, -1", 0xfd20) == 0);
    ASSERT(insn_err("jr nz, $100") == 0);
    ASSERT(insn_is("jr z, 16", 0xe28) == 0);
    ASSERT(insn_is("jr z, -1", 0xfd28) == 0);
    ASSERT(insn_err("jr z, $100") == 0);
    ASSERT(insn_is("jr nc, 16", 0xe30) == 0);
    ASSERT(insn_is("jr nc, -1", 0xfd30) == 0);
    ASSERT(insn_err("jr nc, $100") == 0);
    ASSERT(insn_is("jr c, 16", 0xe38) == 0);
    ASSERT(insn_is("jr c, -1", 0xfd38) == 0);
    ASSERT(insn_err("jr c, $100") == 0);
    return 0;
}

static int jp_label_test(void)
{
    ASSERT(insn_is("label1:\n    jp label1", 0xc3) == 0);
    ASSERT(insn_is("nop\nlabel1:\n    jp label1", 0x1c300) == 0);
    ASSERT(insn_err("label1\n    jp label1") == 0);
    ASSERT(insn_is("jp label1\nlabel1:", 0x3c3) == 0);
    ASSERT(insn_err("jp invalid_label") == 0);

    ASSERT(insn_is("label1:\n    jp nz, label1", 0xc2) == 0);
    ASSERT(insn_is("nop\nlabel1:\n    jp nz, label1", 0x1c200) == 0);
    ASSERT(insn_is("jp nz, label1\nlabel1:", 0x3c2) == 0);
    ASSERT(insn_err("jp nz, invalid_label") == 0);
    return 0;
}

static int jr_label_test(void)
{
    ASSERT(insn_is("label1:\n    jr label1", 0xfe18) == 0);
    ASSERT(insn_is("label1:\n    nop\n    jr label1", 0xfd1800) == 0);
    ASSERT(insn_is("jr label1\nlabel1:", 0x18) == 0);
    ASSERT(insn_err("jr invalid_label") == 0);

    ASSERT(insn_is("label1:\n    jr nz, label1", 0xfe20) == 0);
    ASSERT(insn_is("label1:\n    nop\n    jr nz, label1", 0xfd2000) == 0);
    ASSERT(insn_is("jr nz, label1\nlabel1:", 0x20) == 0);
    ASSERT(insn_err("jr nz, invalid_label") == 0);
    return 0;
}

static int ld_a_test(void)
{
    ASSERT(insn_is("ld a, [bc]", 0x0a) == 0);
    ASSERT(insn_is("ld a, [de]", 0x1a) == 0);
    ASSERT(insn_is("ld a, [hl+]", 0x2a) == 0);
    ASSERT(insn_is("ld a, [hl-]", 0x3a) == 0);
    ASSERT(insn_is("ld a, 0", 0x3e) == 0);
    ASSERT(insn_is("ld a, 16", 0x103e) == 0);
    ASSERT(insn_is("ld a, $ff", 0xff3e) == 0);
    ASSERT(insn_err("ld a, $100") == 0);
    ASSERT(insn_err("ld a, 256") == 0);
    ASSERT(insn_err("ld a, x") == 0);
    ASSERT(insn_is("ld a, 'a'", 0x613e) == 0);
    ASSERT(insn_is("ld a, 'Z'", 0x5a3e) == 0);
    ASSERT(insn_err("ld a, 'ZZ'") == 0);
    ASSERT(insn_err("ld a, ''") == 0);
    ASSERT(insn_err("ld a, '") == 0);
    ASSERT(insn_err("ld a, 'a") == 0);
    ASSERT(insn_is("ld a, b", 0x78) == 0);
    ASSERT(insn_is("ld a, c", 0x79) == 0);
    ASSERT(insn_is("ld a, d", 0x7a) == 0);
    ASSERT(insn_is("ld a, e", 0x7b) == 0);
    ASSERT(insn_is("ld a, h", 0x7c) == 0);
    ASSERT(insn_is("ld a, l", 0x7d) == 0);
    ASSERT(insn_is("ld a, [hl]", 0x7e) == 0);
    ASSERT(insn_is("ld a, a", 0x7f) == 0);
    ASSERT(insn_is("ld a, [c]", 0xf2) == 0);
    ASSERT(insn_is("ldh a, [c]", 0xf2) == 0);
    ASSERT(insn_is("ldh a, [0]", 0xf0) == 0);
    ASSERT(insn_is("ldh a, [16]", 0x10f0) == 0);
    ASSERT(insn_is("ldh a, [$ff]", 0xfff0) == 0);
    ASSERT(insn_err("ldh a, [$100]") == 0);
    ASSERT(insn_err("ld a, ($ff01 + 0)") == 0);
    ASSERT(insn_is("ld a, [$ff01]", 0xff01fa) == 0);
    ASSERT(insn_is("ld a, [0]", 0xfa) == 0);
    return 0;
}

static int ld_b_test(void)
{
    ASSERT(insn_is("ld b, 0", 0x06) == 0);
    ASSERT(insn_is("ld b, 16", 0x1006) == 0);
    ASSERT(insn_is("ld b, $ff", 0xff06) == 0);
    ASSERT(insn_err("ld b, $100") == 0);
    ASSERT(insn_err("ld b, 256") == 0);
    ASSERT(insn_err("ld b, x") == 0);
    ASSERT(insn_is("ld b, 'a'", 0x6106) == 0);
    ASSERT(insn_is("ld b, 'Z'", 0x5a06) == 0);
    ASSERT(insn_err("ld b, 'ZZ'") == 0);
    ASSERT(insn_is("ld b, b", 0x40) == 0);
    ASSERT(insn_is("ld b, c", 0x41) == 0);
    ASSERT(insn_is("ld b, d", 0x42) == 0);
    ASSERT(insn_is("ld b, e", 0x43) == 0);
    ASSERT(insn_is("ld b, h", 0x44) == 0);
    ASSERT(insn_is("ld b, l", 0x45) == 0);
    ASSERT(insn_is("ld b, [hl]", 0x46) == 0);
    ASSERT(insn_is("ld b, a", 0x47) == 0);
    return 0;
}

static int ld_c_test(void)
{
    ASSERT(insn_is("ld c, 0", 0x0e) == 0);
    ASSERT(insn_is("ld c, 16", 0x100e) == 0);
    ASSERT(insn_is("ld c, $ff", 0xff0e) == 0);
    ASSERT(insn_err("ld c, $100") == 0);
    ASSERT(insn_err("ld c, 256") == 0);
    ASSERT(insn_err("ld c, x") == 0);
    ASSERT(insn_is("ld c, 'a'", 0x610e) == 0);
    ASSERT(insn_is("ld c, 'Z'", 0x5a0e) == 0);
    ASSERT(insn_err("ld c, 'ZZ'") == 0);
    ASSERT(insn_is("ld c, b", 0x48) == 0);
    ASSERT(insn_is("ld c, c", 0x49) == 0);
    ASSERT(insn_is("ld c, d", 0x4a) == 0);
    ASSERT(insn_is("ld c, e", 0x4b) == 0);
    ASSERT(insn_is("ld c, h", 0x4c) == 0);
    ASSERT(insn_is("ld c, l", 0x4d) == 0);
    ASSERT(insn_is("ld c, [hl]", 0x4e) == 0);
    ASSERT(insn_is("ld c, a", 0x4f) == 0);
    return 0;
}

static int ld_d_test(void)
{
    ASSERT(insn_is("ld d, 0", 0x16) == 0);
    ASSERT(insn_is("ld d, 16", 0x1016) == 0);
    ASSERT(insn_is("ld d, $ff", 0xff16) == 0);
    ASSERT(insn_err("ld d, $100") == 0);
    ASSERT(insn_err("ld d, 256") == 0);
    ASSERT(insn_err("ld d, x") == 0);
    ASSERT(insn_is("ld d, 'a'", 0x6116) == 0);
    ASSERT(insn_is("ld d, 'Z'", 0x5a16) == 0);
    ASSERT(insn_err("ld d, 'ZZ'") == 0);
    ASSERT(insn_is("ld d, b", 0x50) == 0);
    ASSERT(insn_is("ld d, c", 0x51) == 0);
    ASSERT(insn_is("ld d, d", 0x52) == 0);
    ASSERT(insn_is("ld d, e", 0x53) == 0);
    ASSERT(insn_is("ld d, h", 0x54) == 0);
    ASSERT(insn_is("ld d, l", 0x55) == 0);
    ASSERT(insn_is("ld d, [hl]", 0x56) == 0);
    ASSERT(insn_is("ld d, a", 0x57) == 0);
    return 0;
}

static int ld_e_test(void)
{
    ASSERT(insn_is("ld e, 0", 0x1e) == 0);
    ASSERT(insn_is("ld e, 16", 0x101e) == 0);
    ASSERT(insn_is("ld e, $ff", 0xff1e) == 0);
    ASSERT(insn_err("ld e, $100") == 0);
    ASSERT(insn_err("ld e, 256") == 0);
    ASSERT(insn_err("ld e, x") == 0);
    ASSERT(insn_is("ld e, 'a'", 0x611e) == 0);
    ASSERT(insn_is("ld e, 'Z'", 0x5a1e) == 0);
    ASSERT(insn_err("ld e, 'ZZ'") == 0);
    ASSERT(insn_is("ld e, b", 0x58) == 0);
    ASSERT(insn_is("ld e, c", 0x59) == 0);
    ASSERT(insn_is("ld e, d", 0x5a) == 0);
    ASSERT(insn_is("ld e, e", 0x5b) == 0);
    ASSERT(insn_is("ld e, h", 0x5c) == 0);
    ASSERT(insn_is("ld e, l", 0x5d) == 0);
    ASSERT(insn_is("ld e, [hl]", 0x5e) == 0);
    ASSERT(insn_is("ld e, a", 0x5f) == 0);
    return 0;
}

static int ld_h_test(void)
{
    ASSERT(insn_is("ld h, 0", 0x26) == 0);
    ASSERT(insn_is("ld h, 16", 0x1026) == 0);
    ASSERT(insn_is("ld h, $ff", 0xff26) == 0);
    ASSERT(insn_err("ld h, $100") == 0);
    ASSERT(insn_err("ld h, 256") == 0);
    ASSERT(insn_err("ld h, x") == 0);
    ASSERT(insn_is("ld h, 'a'", 0x6126) == 0);
    ASSERT(insn_is("ld h, 'Z'", 0x5a26) == 0);
    ASSERT(insn_err("ld h, 'ZZ'") == 0);
    ASSERT(insn_is("ld h, b", 0x60) == 0);
    ASSERT(insn_is("ld h, c", 0x61) == 0);
    ASSERT(insn_is("ld h, d", 0x62) == 0);
    ASSERT(insn_is("ld h, e", 0x63) == 0);
    ASSERT(insn_is("ld h, h", 0x64) == 0);
    ASSERT(insn_is("ld h, l", 0x65) == 0);
    ASSERT(insn_is("ld h, [hl]", 0x66) == 0);
    ASSERT(insn_is("ld h, a", 0x67) == 0);
    return 0;
}

static int ld_l_test(void)
{
    ASSERT(insn_is("ld l, 0", 0x2e) == 0);
    ASSERT(insn_is("ld l, 16", 0x102e) == 0);
    ASSERT(insn_is("ld l, $ff", 0xff2e) == 0);
    ASSERT(insn_err("ld l, $100") == 0);
    ASSERT(insn_err("ld l, 256") == 0);
    ASSERT(insn_err("ld l, x") == 0);
    ASSERT(insn_is("ld l, 'a'", 0x612e) == 0);
    ASSERT(insn_is("ld l, 'Z'", 0x5a2e) == 0);
    ASSERT(insn_err("ld l, 'ZZ'") == 0);
    ASSERT(insn_is("ld l, b", 0x68) == 0);
    ASSERT(insn_is("ld l, c", 0x69) == 0);
    ASSERT(insn_is("ld l, d", 0x6a) == 0);
    ASSERT(insn_is("ld l, e", 0x6b) == 0);
    ASSERT(insn_is("ld l, h", 0x6c) == 0);
    ASSERT(insn_is("ld l, l", 0x6d) == 0);
    ASSERT(insn_is("ld l, [hl]", 0x6e) == 0);
    ASSERT(insn_is("ld l, a", 0x6f) == 0);
    return 0;
}

static int ld_reg16_test(void)
{
    ASSERT(insn_is("ld bc, 0", 0x01) == 0);
    ASSERT(insn_is("ld bc, $ffff", 0xffff01) == 0);
    ASSERT(insn_err("ld bc, [10]") == 0);
    ASSERT(insn_is("ld bc, 'a'", 0x6101) == 0);
    ASSERT(insn_is("ld de, 0", 0x11) == 0);
    ASSERT(insn_is("ld de, $ffff", 0xffff11) == 0);
    ASSERT(insn_err("ld de, [10]") == 0);
    ASSERT(insn_is("ld de, 'a'", 0x6111) == 0);
    ASSERT(insn_is("ld hl, 0", 0x21) == 0);
    ASSERT(insn_is("ld hl, $ffff", 0xffff21) == 0);
    ASSERT(insn_err("ld hl, [10]") == 0);
    ASSERT(insn_is("ld hl, 'a'", 0x6121) == 0);
    ASSERT(insn_is("ld hl, sp+0", 0xf8) == 0);
    ASSERT(insn_is("ld hl, sp + $10", 0x10f8) == 0);
    ASSERT(insn_is("ld hl, sp + 16", 0x10f8) == 0);
    ASSERT(insn_is("ld hl, sp + -16", 0xf0f8) == 0);
    ASSERT(insn_is("ld hl, sp + -128", 0x80f8) == 0);
    ASSERT(insn_is("ld hl, sp + 127", 0x7ff8) == 0);
    ASSERT(insn_is("ld hl, sp + 'a'", 0x61f8) == 0);
    ASSERT(insn_is("ld sp, hl", 0xf9) == 0);
    return 0;
}

static int ld_store_test(void)
{
    ASSERT(insn_is("ld [bc], a", 0x02) == 0);
    ASSERT(insn_is("ld [de], a", 0x12) == 0);
    ASSERT(insn_is("ld [hl], 0", 0x36) == 0);
    ASSERT(insn_is("ld [hl], 16", 0x1036) == 0);
    ASSERT(insn_is("ld [hl], $ff", 0xff36) == 0);
    ASSERT(insn_err("ld [hl], $100") == 0);
    ASSERT(insn_is("ld [hl], 'a'", 0x6136) == 0);
    ASSERT(insn_is("ld [hl], b", 0x70) == 0);
    ASSERT(insn_is("ld [hl], c", 0x71) == 0);
    ASSERT(insn_is("ld [hl], d", 0x72) == 0);
    ASSERT(insn_is("ld [hl], e", 0x73) == 0);
    ASSERT(insn_is("ld [hl], h", 0x74) == 0);
    ASSERT(insn_is("ld [hl], l", 0x75) == 0);
    ASSERT(insn_is("ld [hl], a", 0x77) == 0);
    ASSERT(insn_is("ld [0], a", 0xea) == 0);
    ASSERT(insn_is("ld [16], a", 0x10ea) == 0);
    ASSERT(insn_is("ld [$10], a", 0x10ea) == 0);
    ASSERT(insn_is("ld ['a'], a", 0x61ea) == 0);
    ASSERT(insn_is("ld [$ffff], a", 0xffffea) == 0);
    ASSERT(insn_is("ld [0], sp", 0x08) == 0);
    ASSERT(insn_is("ld [16], sp", 0x1008) == 0);
    ASSERT(insn_is("ld [$10], sp", 0x1008) == 0);
    ASSERT(insn_is("ld ['a'], sp", 0x6108) == 0);
    ASSERT(insn_is("ld [$ffff], sp", 0xffff08) == 0);
    ASSERT(insn_err("ld [0], b") == 0);
    ASSERT(insn_is("ldh [c], a", 0xe2) == 0);
    ASSERT(insn_err("ld ($ff00 + c), b") == 0);
    ASSERT(insn_is("ldh [0], a", 0xe0) == 0);
    ASSERT(insn_is("ldh [16], a", 0x10e0) == 0);
    ASSERT(insn_is("ldh [$10], a", 0x10e0) == 0);
    ASSERT(insn_is("ldh [$ff], a", 0xffe0) == 0);
    ASSERT(insn_err("ldh [$100], a") == 0);
    ASSERT(insn_err("ld ($ff00 + $ff), b") == 0);
    ASSERT(insn_is("ldh ['a'], a", 0x61e0) == 0);
    return 0;
}

static int ldi_test(void)
{
    ASSERT(insn_is("ldi [hl], a", 0x22) == 0);
    ASSERT(insn_err("ldi [de], a") == 0);
    ASSERT(insn_err("ldi [hl], b") == 0);
    ASSERT(insn_is("ldi a, [hl]", 0x2a) == 0);
    ASSERT(insn_err("ldi a, [de]") == 0);
    ASSERT(insn_err("ldi b, [hl]") == 0);
    return 0;
}

static int ldd_test(void)
{
    ASSERT(insn_is("ldd [hl], a", 0x32) == 0);
    ASSERT(insn_err("ldd [de], a") == 0);
    ASSERT(insn_err("ldd [hl], b") == 0);
    ASSERT(insn_is("ldd a, [hl]", 0x3a) == 0);
    ASSERT(insn_err("ldd a, [de]") == 0);
    ASSERT(insn_err("ldd b, [hl]") == 0);
    return 0;
}

static int or_test(void)
{
    ASSERT(insn_is("or b", 0xb0) == 0);
    ASSERT(insn_is("or c", 0xb1) == 0);
    ASSERT(insn_is("or d", 0xb2) == 0);
    ASSERT(insn_is("or e", 0xb3) == 0);
    ASSERT(insn_is("or h", 0xb4) == 0);
    ASSERT(insn_is("or l", 0xb5) == 0);
    ASSERT(insn_is("or [hl]", 0xb6) == 0);
    ASSERT(insn_is("or a", 0xb7) == 0);
    ASSERT(insn_is("or 0", 0xf6) == 0);
    ASSERT(insn_is("or 16", 0x10f6) == 0);
    ASSERT(insn_is("or $ff", 0xfff6) == 0);
    ASSERT(insn_err("or $100") == 0);
    ASSERT(insn_err("or 256") == 0);
    ASSERT(insn_err("or x") == 0);
    ASSERT(insn_err("or [bc]") == 0);
    return 0;
}

static int pop_test(void)
{
    ASSERT(insn_is("pop bc", 0xc1) == 0);
    ASSERT(insn_is("pop de", 0xd1) == 0);
    ASSERT(insn_is("pop hl", 0xe1) == 0);
    ASSERT(insn_is("pop af", 0xf1) == 0);
    return 0;
}

static int push_test(void)
{
    ASSERT(insn_is("push bc", 0xc5) == 0);
    ASSERT(insn_is("push de", 0xd5) == 0);
    ASSERT(insn_is("push hl", 0xe5) == 0);
    ASSERT(insn_is("push af", 0xf5) == 0);
    return 0;
}

static int res_test(void)
{
    ASSERT(insn_is("res 0, b", 0x80cb) == 0);
    ASSERT(insn_is("res 0, c", 0x81cb) == 0);
    ASSERT(insn_is("res 0, d", 0x82cb) == 0);
    ASSERT(insn_is("res 0, e", 0x83cb) == 0);
    ASSERT(insn_is("res 0, h", 0x84cb) == 0);
    ASSERT(insn_is("res 0, l", 0x85cb) == 0);
    ASSERT(insn_is("res 0, [hl]", 0x86cb) == 0);
    ASSERT(insn_is("res 0, a", 0x87cb) == 0);
    ASSERT(insn_is("res 1, b", 0x88cb) == 0);
    ASSERT(insn_is("res 1, c", 0x89cb) == 0);
    ASSERT(insn_is("res 1, d", 0x8acb) == 0);
    ASSERT(insn_is("res 1, e", 0x8bcb) == 0);
    ASSERT(insn_is("res 1, h", 0x8ccb) == 0);
    ASSERT(insn_is("res 1, l", 0x8dcb) == 0);
    ASSERT(insn_is("res 1, [hl]", 0x8ecb) == 0);
    ASSERT(insn_is("res 1, a", 0x8fcb) == 0);
    ASSERT(insn_is("res 2, b", 0x90cb) == 0);
    ASSERT(insn_is("res 2, c", 0x91cb) == 0);
    ASSERT(insn_is("res 2, d", 0x92cb) == 0);
    ASSERT(insn_is("res 2, e", 0x93cb) == 0);
    ASSERT(insn_is("res 2, h", 0x94cb) == 0);
    ASSERT(insn_is("res 2, l", 0x95cb) == 0);
    ASSERT(insn_is("res 2, [hl]", 0x96cb) == 0);
    ASSERT(insn_is("res 2, a", 0x97cb) == 0);
    ASSERT(insn_is("res 3, b", 0x98cb) == 0);
    ASSERT(insn_is("res 3, c", 0x99cb) == 0);
    ASSERT(insn_is("res 3, d", 0x9acb) == 0);
    ASSERT(insn_is("res 3, e", 0x9bcb) == 0);
    ASSERT(insn_is("res 3, h", 0x9ccb) == 0);
    ASSERT(insn_is("res 3, l", 0x9dcb) == 0);
    ASSERT(insn_is("res 3, [hl]", 0x9ecb) == 0);
    ASSERT(insn_is("res 3, a", 0x9fcb) == 0);
    ASSERT(insn_is("res 4, b", 0xa0cb) == 0);
    ASSERT(insn_is("res 4, c", 0xa1cb) == 0);
    ASSERT(insn_is("res 4, d", 0xa2cb) == 0);
    ASSERT(insn_is("res 4, e", 0xa3cb) == 0);
    ASSERT(insn_is("res 4, h", 0xa4cb) == 0);
    ASSERT(insn_is("res 4, l", 0xa5cb) == 0);
    ASSERT(insn_is("res 4, [hl]", 0xa6cb) == 0);
    ASSERT(insn_is("res 4, a", 0xa7cb) == 0);
    ASSERT(insn_is("res 5, b", 0xa8cb) == 0);
    ASSERT(insn_is("res 5, c", 0xa9cb) == 0);
    ASSERT(insn_is("res 5, d", 0xaacb) == 0);
    ASSERT(insn_is("res 5, e", 0xabcb) == 0);
    ASSERT(insn_is("res 5, h", 0xaccb) == 0);
    ASSERT(insn_is("res 5, l", 0xadcb) == 0);
    ASSERT(insn_is("res 5, [hl]", 0xaecb) == 0);
    ASSERT(insn_is("res 5, a", 0xafcb) == 0);
    ASSERT(insn_is("res 6, b", 0xb0cb) == 0);
    ASSERT(insn_is("res 6, c", 0xb1cb) == 0);
    ASSERT(insn_is("res 6, d", 0xb2cb) == 0);
    ASSERT(insn_is("res 6, e", 0xb3cb) == 0);
    ASSERT(insn_is("res 6, h", 0xb4cb) == 0);
    ASSERT(insn_is("res 6, l", 0xb5cb) == 0);
    ASSERT(insn_is("res 6, [hl]", 0xb6cb) == 0);
    ASSERT(insn_is("res 6, a", 0xb7cb) == 0);
    ASSERT(insn_is("res 7, b", 0xb8cb) == 0);
    ASSERT(insn_is("res 7, c", 0xb9cb) == 0);
    ASSERT(insn_is("res 7, d", 0xbacb) == 0);
    ASSERT(insn_is("res 7, e", 0xbbcb) == 0);
    ASSERT(insn_is("res 7, h", 0xbccb) == 0);
    ASSERT(insn_is("res 7, l", 0xbdcb) == 0);
    ASSERT(insn_is("res 7, [hl]", 0xbecb) == 0);
    ASSERT(insn_is("res 7, a", 0xbfcb) == 0);
    ASSERT(insn_err("res 8, b") == 0);
    return 0;
}

static int ret_test(void)
{
    ASSERT(insn_is("ret nz", 0xc0) == 0);
    ASSERT(insn_is("ret z", 0xc8) == 0);
    ASSERT(insn_is("ret", 0xc9) == 0);
    ASSERT(insn_is("ret nc", 0xd0) == 0);
    ASSERT(insn_is("ret c", 0xd8) == 0);
    return 0;
}

static int rl_test(void)
{
    ASSERT(insn_is("rl b", 0x10cb) == 0);
    ASSERT(insn_is("rl c", 0x11cb) == 0);
    ASSERT(insn_is("rl d", 0x12cb) == 0);
    ASSERT(insn_is("rl e", 0x13cb) == 0);
    ASSERT(insn_is("rl h", 0x14cb) == 0);
    ASSERT(insn_is("rl l", 0x15cb) == 0);
    ASSERT(insn_is("rl [hl]", 0x16cb) == 0);
    ASSERT(insn_is("rl a", 0x17cb) == 0);
    return 0;
}

static int rlc_test(void)
{
    ASSERT(insn_is("rlc b", 0x00cb) == 0);
    ASSERT(insn_is("rlc c", 0x01cb) == 0);
    ASSERT(insn_is("rlc d", 0x02cb) == 0);
    ASSERT(insn_is("rlc e", 0x03cb) == 0);
    ASSERT(insn_is("rlc h", 0x04cb) == 0);
    ASSERT(insn_is("rlc l", 0x05cb) == 0);
    ASSERT(insn_is("rlc [hl]", 0x06cb) == 0);
    ASSERT(insn_is("rlc a", 0x07cb) == 0);
    return 0;
}

static int rr_test(void)
{
    ASSERT(insn_is("rr b", 0x18cb) == 0);
    ASSERT(insn_is("rr c", 0x19cb) == 0);
    ASSERT(insn_is("rr d", 0x1acb) == 0);
    ASSERT(insn_is("rr e", 0x1bcb) == 0);
    ASSERT(insn_is("rr h", 0x1ccb) == 0);
    ASSERT(insn_is("rr l", 0x1dcb) == 0);
    ASSERT(insn_is("rr [hl]", 0x1ecb) == 0);
    ASSERT(insn_is("rr a", 0x1fcb) == 0);
    return 0;
}

static int rrc_test(void)
{
    ASSERT(insn_is("rrc b", 0x08cb) == 0);
    ASSERT(insn_is("rrc c", 0x09cb) == 0);
    ASSERT(insn_is("rrc d", 0x0acb) == 0);
    ASSERT(insn_is("rrc e", 0x0bcb) == 0);
    ASSERT(insn_is("rrc h", 0x0ccb) == 0);
    ASSERT(insn_is("rrc l", 0x0dcb) == 0);
    ASSERT(insn_is("rrc [hl]", 0x0ecb) == 0);
    ASSERT(insn_is("rrc a", 0x0fcb) == 0);
    return 0;
}

static int rst_test(void)
{
    ASSERT(insn_is("rst $00", 0xc7) == 0);
    ASSERT(insn_is("rst $08", 0xcf) == 0);
    ASSERT(insn_is("rst $10", 0xd7) == 0);
    ASSERT(insn_is("rst $18", 0xdf) == 0);
    ASSERT(insn_is("rst $20", 0xe7) == 0);
    ASSERT(insn_is("rst $28", 0xef) == 0);
    ASSERT(insn_is("rst $30", 0xf7) == 0);
    ASSERT(insn_is("rst $38", 0xff) == 0);
    ASSERT(insn_err("rst $40") == 0);
    return 0;
}

static int sbc_test(void)
{
    ASSERT(insn_is("sbc a, b", 0x98) == 0);
    ASSERT(insn_is("sbc a, c", 0x99) == 0);
    ASSERT(insn_is("sbc a, d", 0x9a) == 0);
    ASSERT(insn_is("sbc a, e", 0x9b) == 0);
    ASSERT(insn_is("sbc a, h", 0x9c) == 0);
    ASSERT(insn_is("sbc a, l", 0x9d) == 0);
    ASSERT(insn_is("sbc a, [hl]", 0x9e) == 0);
    ASSERT(insn_is("sbc a, a", 0x9f) == 0);
    ASSERT(insn_is("sbc a, 0", 0xde) == 0);
    ASSERT(insn_is("sbc a, 16", 0x10de) == 0);
    ASSERT(insn_is("sbc a, $ff", 0xffde) == 0);
    ASSERT(insn_err("sbc a, $100") == 0);
    ASSERT(insn_err("sbc a, 256") == 0);
    ASSERT(insn_err("sbc a, x") == 0);
    ASSERT(insn_err("sbc a, [bc]") == 0);
    ASSERT(insn_err("sbc b, a") == 0);
    return 0;
}

static int set_test(void)
{
    ASSERT(insn_is("set 0, b", 0xc0cb) == 0);
    ASSERT(insn_is("set 0, c", 0xc1cb) == 0);
    ASSERT(insn_is("set 0, d", 0xc2cb) == 0);
    ASSERT(insn_is("set 0, e", 0xc3cb) == 0);
    ASSERT(insn_is("set 0, h", 0xc4cb) == 0);
    ASSERT(insn_is("set 0, l", 0xc5cb) == 0);
    ASSERT(insn_is("set 0, [hl]", 0xc6cb) == 0);
    ASSERT(insn_is("set 0, a", 0xc7cb) == 0);
    ASSERT(insn_is("set 1, b", 0xc8cb) == 0);
    ASSERT(insn_is("set 1, c", 0xc9cb) == 0);
    ASSERT(insn_is("set 1, d", 0xcacb) == 0);
    ASSERT(insn_is("set 1, e", 0xcbcb) == 0);
    ASSERT(insn_is("set 1, h", 0xcccb) == 0);
    ASSERT(insn_is("set 1, l", 0xcdcb) == 0);
    ASSERT(insn_is("set 1, [hl]", 0xcecb) == 0);
    ASSERT(insn_is("set 1, a", 0xcfcb) == 0);
    ASSERT(insn_is("set 2, b", 0xd0cb) == 0);
    ASSERT(insn_is("set 2, c", 0xd1cb) == 0);
    ASSERT(insn_is("set 2, d", 0xd2cb) == 0);
    ASSERT(insn_is("set 2, e", 0xd3cb) == 0);
    ASSERT(insn_is("set 2, h", 0xd4cb) == 0);
    ASSERT(insn_is("set 2, l", 0xd5cb) == 0);
    ASSERT(insn_is("set 2, [hl]", 0xd6cb) == 0);
    ASSERT(insn_is("set 2, a", 0xd7cb) == 0);
    ASSERT(insn_is("set 3, b", 0xd8cb) == 0);
    ASSERT(insn_is("set 3, c", 0xd9cb) == 0);
    ASSERT(insn_is("set 3, d", 0xdacb) == 0);
    ASSERT(insn_is("set 3, e", 0xdbcb) == 0);
    ASSERT(insn_is("set 3, h", 0xdccb) == 0);
    ASSERT(insn_is("set 3, l", 0xddcb) == 0);
    ASSERT(insn_is("set 3, [hl]", 0xdecb) == 0);
    ASSERT(insn_is("set 3, a", 0xdfcb) == 0);
    ASSERT(insn_is("set 4, b", 0xe0cb) == 0);
    ASSERT(insn_is("set 4, c", 0xe1cb) == 0);
    ASSERT(insn_is("set 4, d", 0xe2cb) == 0);
    ASSERT(insn_is("set 4, e", 0xe3cb) == 0);
    ASSERT(insn_is("set 4, h", 0xe4cb) == 0);
    ASSERT(insn_is("set 4, l", 0xe5cb) == 0);
    ASSERT(insn_is("set 4, [hl]", 0xe6cb) == 0);
    ASSERT(insn_is("set 4, a", 0xe7cb) == 0);
    ASSERT(insn_is("set 5, b", 0xe8cb) == 0);
    ASSERT(insn_is("set 5, c", 0xe9cb) == 0);
    ASSERT(insn_is("set 5, d", 0xeacb) == 0);
    ASSERT(insn_is("set 5, e", 0xebcb) == 0);
    ASSERT(insn_is("set 5, h", 0xeccb) == 0);
    ASSERT(insn_is("set 5, l", 0xedcb) == 0);
    ASSERT(insn_is("set 5, [hl]", 0xeecb) == 0);
    ASSERT(insn_is("set 5, a", 0xefcb) == 0);
    ASSERT(insn_is("set 6, b", 0xf0cb) == 0);
    ASSERT(insn_is("set 6, c", 0xf1cb) == 0);
    ASSERT(insn_is("set 6, d", 0xf2cb) == 0);
    ASSERT(insn_is("set 6, e", 0xf3cb) == 0);
    ASSERT(insn_is("set 6, h", 0xf4cb) == 0);
    ASSERT(insn_is("set 6, l", 0xf5cb) == 0);
    ASSERT(insn_is("set 6, [hl]", 0xf6cb) == 0);
    ASSERT(insn_is("set 6, a", 0xf7cb) == 0);
    ASSERT(insn_is("set 7, b", 0xf8cb) == 0);
    ASSERT(insn_is("set 7, c", 0xf9cb) == 0);
    ASSERT(insn_is("set 7, d", 0xfacb) == 0);
    ASSERT(insn_is("set 7, e", 0xfbcb) == 0);
    ASSERT(insn_is("set 7, h", 0xfccb) == 0);
    ASSERT(insn_is("set 7, l", 0xfdcb) == 0);
    ASSERT(insn_is("set 7, [hl]", 0xfecb) == 0);
    ASSERT(insn_is("set 7, a", 0xffcb) == 0);
    ASSERT(insn_err("set 8, b") == 0);
    return 0;
}

static int sla_test(void)
{
    ASSERT(insn_is("sla b", 0x20cb) == 0);
    ASSERT(insn_is("sla c", 0x21cb) == 0);
    ASSERT(insn_is("sla d", 0x22cb) == 0);
    ASSERT(insn_is("sla e", 0x23cb) == 0);
    ASSERT(insn_is("sla h", 0x24cb) == 0);
    ASSERT(insn_is("sla l", 0x25cb) == 0);
    ASSERT(insn_is("sla [hl]", 0x26cb) == 0);
    ASSERT(insn_is("sla a", 0x27cb) == 0);
    return 0;
}

static int sra_test(void)
{
    ASSERT(insn_is("sra b", 0x28cb) == 0);
    ASSERT(insn_is("sra c", 0x29cb) == 0);
    ASSERT(insn_is("sra d", 0x2acb) == 0);
    ASSERT(insn_is("sra e", 0x2bcb) == 0);
    ASSERT(insn_is("sra h", 0x2ccb) == 0);
    ASSERT(insn_is("sra l", 0x2dcb) == 0);
    ASSERT(insn_is("sra [hl]", 0x2ecb) == 0);
    ASSERT(insn_is("sra a", 0x2fcb) == 0);
    return 0;
}

static int srl_test(void)
{
    ASSERT(insn_is("srl b", 0x38cb) == 0);
    ASSERT(insn_is("srl c", 0x39cb) == 0);
    ASSERT(insn_is("srl d", 0x3acb) == 0);
    ASSERT(insn_is("srl e", 0x3bcb) == 0);
    ASSERT(insn_is("srl h", 0x3ccb) == 0);
    ASSERT(insn_is("srl l", 0x3dcb) == 0);
    ASSERT(insn_is("srl [hl]", 0x3ecb) == 0);
    ASSERT(insn_is("srl a", 0x3fcb) == 0);
    return 0;
}

static int sub_test(void)
{
    ASSERT(insn_is("sub b", 0x90) == 0);
    ASSERT(insn_is("sub c", 0x91) == 0);
    ASSERT(insn_is("sub d", 0x92) == 0);
    ASSERT(insn_is("sub e", 0x93) == 0);
    ASSERT(insn_is("sub h", 0x94) == 0);
    ASSERT(insn_is("sub l", 0x95) == 0);
    ASSERT(insn_is("sub [hl]", 0x96) == 0);
    ASSERT(insn_is("sub a", 0x97) == 0);
    ASSERT(insn_is("sub 0", 0xd6) == 0);
    ASSERT(insn_is("sub 16", 0x10d6) == 0);
    ASSERT(insn_is("sub $ff", 0xffd6) == 0);
    ASSERT(insn_err("sub $100") == 0);
    ASSERT(insn_err("sub 256") == 0);
    ASSERT(insn_err("sub x") == 0);
    ASSERT(insn_err("sub [bc]") == 0);
    return 0;
}

static int swap_test(void)
{
    ASSERT(insn_is("swap b", 0x30cb) == 0);
    ASSERT(insn_is("swap c", 0x31cb) == 0);
    ASSERT(insn_is("swap d", 0x32cb) == 0);
    ASSERT(insn_is("swap e", 0x33cb) == 0);
    ASSERT(insn_is("swap h", 0x34cb) == 0);
    ASSERT(insn_is("swap l", 0x35cb) == 0);
    ASSERT(insn_is("swap [hl]", 0x36cb) == 0);
    ASSERT(insn_is("swap a", 0x37cb) == 0);
    return 0;
}

static int xor_test(void)
{
    ASSERT(insn_is("xor b", 0xa8) == 0);
    ASSERT(insn_is("xor c", 0xa9) == 0);
    ASSERT(insn_is("xor d", 0xaa) == 0);
    ASSERT(insn_is("xor e", 0xab) == 0);
    ASSERT(insn_is("xor h", 0xac) == 0);
    ASSERT(insn_is("xor l", 0xad) == 0);
    ASSERT(insn_is("xor [hl]", 0xae) == 0);
    ASSERT(insn_is("xor a", 0xaf) == 0);
    ASSERT(insn_is("xor 0", 0xee) == 0);
    ASSERT(insn_is("xor 16", 0x10ee) == 0);
    ASSERT(insn_is("xor $ff", 0xffee) == 0);
    ASSERT(insn_err("xor $100") == 0);
    ASSERT(insn_err("xor 256") == 0);
    ASSERT(insn_err("xor x") == 0);
    ASSERT(insn_err("xor [bc]") == 0);
    return 0;
}

static int other_test(void)
{
    ASSERT(insn_is("ccf", 0x3f) == 0);
    ASSERT(insn_is("cpl", 0x2f) == 0);
    ASSERT(insn_is("daa", 0x27) == 0);
    ASSERT(insn_is("di", 0xf3) == 0);
    ASSERT(insn_is("ei", 0xfb) == 0);
    ASSERT(insn_is("halt", 0x76) == 0);
    ASSERT(insn_is("nop", 0x00) == 0);
    ASSERT(insn_is("reti", 0xd9) == 0);
    ASSERT(insn_is("rla", 0x17) == 0);
    ASSERT(insn_is("rlca", 0x07) == 0);
    ASSERT(insn_is("rra", 0x1f) == 0);
    ASSERT(insn_is("rrca", 0x0f) == 0);
    ASSERT(insn_is("scf", 0x37) == 0);
    ASSERT(insn_is("stop", 0x10) == 0);
    return 0;
}

static int comment_test(void)
{
    ASSERT(insn_is("ccf ; test comment", 0x3f) == 0);
    ASSERT(insn_is("; test comment\nccf", 0x3f) == 0);
    ASSERT(insn_is("; test comment", 0x0) == 0);
    return 0;
}

void insn_test(void)
{
    ut_run(adc_test);
    ut_run(add_test);
    ut_run(and_test);
    ut_run(bit_test);
    ut_run(call_test);
    ut_run(cp_test);
    ut_run(db_test);
    ut_run(dec_test);
    ut_run(inc_test);
    ut_run(jp_test);
    ut_run(jr_test);
    ut_run(jp_label_test);
    ut_run(jr_label_test);
    ut_run(ld_a_test);
    ut_run(ld_b_test);
    ut_run(ld_c_test);
    ut_run(ld_d_test);
    ut_run(ld_e_test);
    ut_run(ld_h_test);
    ut_run(ld_l_test);
    ut_run(ld_reg16_test);
    ut_run(ld_store_test);
    ut_run(ldi_test);
    ut_run(ldd_test);
    ut_run(or_test);
    ut_run(pop_test);
    ut_run(push_test);
    ut_run(res_test);
    ut_run(ret_test);
    ut_run(rl_test);
    ut_run(rlc_test);
    ut_run(rr_test);
    ut_run(rrc_test);
    ut_run(rst_test);
    ut_run(sbc_test);
    ut_run(set_test);
    ut_run(sla_test);
    ut_run(sra_test);
    ut_run(srl_test);
    ut_run(sub_test);
    ut_run(swap_test);
    ut_run(xor_test);
    ut_run(other_test);
    ut_run(comment_test);
}
