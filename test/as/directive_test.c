#include <stdint.h>
#include "asm.h"
#include "ut.h"

void directive_test(void);

#define BYTES(src, ...)                                      \
    do {                                                     \
        const uint8_t want[] = {__VA_ARGS__};                \
        ASSERT(asm_bytes_are(src, want, sizeof(want)) == 0); \
    } while (0)

static int label_test(void)
{
    /* A label takes the address of the byte that follows it. */
    BYTES("Start:\n"
          "    nop\n"
          "    jp Start\n",
          0x00, 0xc3, 0x00, 0x00);

    /* Forward references resolve once the label is seen. */
    BYTES("    jp Later\n"
          "    nop\n"
          "Later:\n"
          "    halt\n",
          0xc3, 0x04, 0x00, 0x00, 0x76);

    /* '::' exports, and still defines the label. */
    BYTES("Exported::\n"
          "    jp Exported\n",
          0xc3, 0x00, 0x00);
    return 0;
}

static int local_label_test(void)
{
    /*
     * A .local belongs to the preceding global label, so the same spelling in
     * two routines is two distinct symbols.
     */
    BYTES("One:\n"
          "    jr .loop\n"
          ".loop\n"
          "    nop\n"
          "Two:\n"
          "    jr .loop\n"
          ".loop\n"
          "    nop\n",
          0x18, 0x00, 0x00, 0x18, 0x00, 0x00);

    /* A colon after a local label is allowed but not required. */
    BYTES("Top:\n"
          ".here:\n"
          "    jr .here\n",
          0x18, 0xfe);
    return 0;
}

static int equ_test(void)
{
    BYTES("DEF Value EQU $42\n"
          "    ld a, Value\n",
          0x3e, 0x42);

    /* The bare form without DEF is accepted too. */
    BYTES("Value EQU 7\n"
          "    ld a, Value\n",
          0x3e, 0x07);

    /* Constants take part in expressions. */
    BYTES("DEF Base EQU $10\n"
          "DEF Off  EQU 3\n"
          "    ld a, Base + Off * 2\n",
          0x3e, 0x16);

    /* '=' is redefinable; EQU is not. */
    BYTES("DEF X = 1\n"
          "DEF X = 2\n"
          "    ld a, X\n",
          0x3e, 0x02);
    ASSERT(insn_err("DEF Y EQU 1\nDEF Y EQU 2\n") == 0);
    return 0;
}

static int data_test(void)
{
    BYTES("db 1, 2, $ff\n", 0x01, 0x02, 0xff);
    BYTES("db \"AB\", 0\n", 0x41, 0x42, 0x00);
    BYTES("db \"a\\nb\"\n", 0x61, 0x0a, 0x62);
    BYTES("dw $1234, $abcd\n", 0x34, 0x12, 0xcd, 0xab);
    BYTES("ds 3\n", 0x00, 0x00, 0x00);
    BYTES("ds 2, $aa\n", 0xaa, 0xaa);

    /* Data can reference labels, forward or back. */
    BYTES("dw Target\n"
          "Target:\n"
          "    nop\n",
          0x02, 0x00, 0x00);
    return 0;
}

static int pc_symbol_test(void)
{
    /* '@' is the address of the current position. */
    BYTES("    nop\n"
          "    db @\n",
          0x00, 0x01);
    BYTES("    ds 4, 0\n"
          "    db @\n",
          0x00, 0x00, 0x00, 0x00, 0x04);
    return 0;
}

static int duplicate_test(void)
{
    ASSERT(insn_err("Dup:\n"
                    "    nop\n"
                    "Dup:\n"
                    "    nop\n") == 0);
    return 0;
}

static int recovery_test(void)
{
    /*
     * A bad statement is reported and parsing resumes on the next line, so a
     * single typo does not hide the rest of the file.
     */
    uint8_t buf[16];
    size_t len = 0;
    int errors = as_assemble("nop\n"
                             "this is not valid\n"
                             "halt\n",
                             1, buf, sizeof(buf), &len);
    ASSERT(errors > 0);
    /* nop and halt still assembled. */
    ASSERT(len == 2);
    ASSERT(buf[0] == 0x00);
    ASSERT(buf[1] == 0x76);
    return 0;
}

static int include_test(void)
{
    /* An include cannot be exercised without the filesystem, so this checks
     * the failure path; the lexer tests cover a successful push. */
    ASSERT(insn_err("INCLUDE \"definitely_missing_file.inc\"\n") == 0);
    return 0;
}

static int halt_encoding_test(void)
{
    /* ld [hl], [hl] would encode as halt, so rgbasm rejects it. */
    ASSERT(insn_err("ld [hl], [hl]") == 0);
    BYTES("halt\n", 0x76);
    return 0;
}

void directive_test(void)
{
    ut_run(label_test);
    ut_run(local_label_test);
    ut_run(equ_test);
    ut_run(data_test);
    ut_run(pc_symbol_test);
    ut_run(duplicate_test);
    ut_run(recovery_test);
    ut_run(include_test);
    ut_run(halt_encoding_test);
}
