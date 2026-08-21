#include <stdint.h>
#include "asm.h"
#include "ut.h"

void macro_test(void);

#define BYTES(src, ...)                                      \
    do {                                                     \
        const uint8_t want[] = {__VA_ARGS__};                \
        ASSERT(asm_bytes_are(src, want, sizeof(want)) == 0); \
    } while (0)

static int macro_basic_test(void)
{
    /* A macro body is assembled at each invocation. */
    BYTES("MACRO Nops\n"
          "    nop\n"
          "    nop\n"
          "ENDM\n"
          "    Nops\n"
          "    halt\n"
          "    Nops\n",
          0x00, 0x00, 0x76, 0x00, 0x00);

    /* Definition alone emits nothing. */
    BYTES("MACRO Unused\n"
          "    halt\n"
          "ENDM\n"
          "    nop\n",
          0x00);
    return 0;
}

static int macro_args_test(void)
{
    /* \1 and \2 splice their argument text in before parsing. */
    BYTES("MACRO LoadPair\n"
          "    ld a, \\1\n"
          "    ld \\2, a\n"
          "ENDM\n"
          "    LoadPair $42, b\n",
          0x3e, 0x42, 0x47);

    /* An argument can be a whole expression. */
    BYTES("MACRO Emit\n"
          "    db \\1\n"
          "ENDM\n"
          "    Emit 1 + 2 * 3\n",
          0x07);

    /* Commas inside brackets do not split arguments. */
    BYTES("MACRO One\n"
          "    ld a, \\1\n"
          "ENDM\n"
          "    One [$1234]\n",
          0xfa, 0x34, 0x12);

    /* Referring past the last argument yields nothing at all. */
    BYTES("MACRO Maybe\n"
          "    db 1\\2\n"
          "ENDM\n"
          "    Maybe\n",
          0x01);
    return 0;
}

static int macro_narg_test(void)
{
    BYTES("MACRO Count\n"
          "    db _NARG\n"
          "ENDM\n"
          "    Count\n"
          "    Count a\n"
          "    Count a, b, c\n",
          0x00, 0x01, 0x03);
    return 0;
}

static int macro_shift_test(void)
{
    /* SHIFT drops the first argument, so \1 walks the list. */
    BYTES("MACRO Walk\n"
          "    db \\1\n"
          "    SHIFT\n"
          "    db \\1\n"
          "ENDM\n"
          "    Walk 7, 9\n",
          0x07, 0x09);
    return 0;
}

static int macro_unique_label_test(void)
{
    /*
     * \@ makes labels inside a macro unique per invocation; without it the
     * second invocation would be a duplicate-symbol error.
     */
    BYTES("MACRO Spin\n"
          "Wait\\@:\n"
          "    jr Wait\\@\n"
          "ENDM\n"
          "    Spin\n"
          "    Spin\n",
          0x18, 0xfe, 0x18, 0xfe);
    return 0;
}

static int rept_test(void)
{
    BYTES("REPT 3\n"
          "    nop\n"
          "ENDR\n",
          0x00, 0x00, 0x00);

    BYTES("REPT 2\n"
          "    db 1, 2\n"
          "ENDR\n"
          "    halt\n",
          0x01, 0x02, 0x01, 0x02, 0x76);

    /* A zero-iteration REPT contributes nothing. */
    BYTES("REPT 0\n"
          "    halt\n"
          "ENDR\n"
          "    nop\n",
          0x00);

    /* REPT nests. */
    BYTES("REPT 2\n"
          "REPT 3\n"
          "    nop\n"
          "ENDR\n"
          "    halt\n"
          "ENDR\n",
          0x00, 0x00, 0x00, 0x76, 0x00, 0x00, 0x00, 0x76);
    return 0;
}

static int for_test(void)
{
    /* FOR v, stop counts 0 .. stop-1. */
    BYTES("FOR i, 4\n"
          "    db i\n"
          "ENDR\n",
          0x00, 0x01, 0x02, 0x03);

    /* FOR v, start, stop */
    BYTES("FOR i, 2, 5\n"
          "    db i\n"
          "ENDR\n",
          0x02, 0x03, 0x04);

    /* FOR v, start, stop, step */
    BYTES("FOR i, 0, 8, 2\n"
          "    db i\n"
          "ENDR\n",
          0x00, 0x02, 0x04, 0x06);

    /* The loop variable takes part in expressions. */
    BYTES("FOR i, 3\n"
          "    db i * 16 + 1\n"
          "ENDR\n",
          0x01, 0x11, 0x21);
    return 0;
}

static int interpolation_test(void)
{
    /*
     * {sym} splices a symbol's value into the source as text, which is why
     * the macro layer cannot run before symbols exist.
     */
    BYTES("DEF N EQU 3\n"
          "DEF Value3 EQU $77\n"
          "    ld a, Value{N}\n",
          0x3e, 0x77);

    BYTES("DEF N EQU 2\n"
          "    db {N}\n",
          0x02);

    /* A hex format spec is honoured. */
    BYTES("DEF Addr EQU 255\n"
          "DEF Ref_ff EQU 9\n"
          "    db Ref_{x:Addr}\n",
          0x09);

    /* Interpolation composes with FOR to build symbol names. */
    BYTES("DEF Item0 EQU 10\n"
          "DEF Item1 EQU 20\n"
          "FOR i, 2\n"
          "    db Item{i}\n"
          "ENDR\n",
          0x0a, 0x14);
    return 0;
}

static int conditional_test(void)
{
    BYTES("IF 1\n"
          "    nop\n"
          "ENDC\n",
          0x00);

    BYTES("IF 0\n"
          "    halt\n"
          "ENDC\n"
          "    nop\n",
          0x00);

    BYTES("IF 0\n"
          "    halt\n"
          "ELSE\n"
          "    nop\n"
          "ENDC\n",
          0x00);

    BYTES("IF 0\n"
          "    db 1\n"
          "ELIF 1\n"
          "    db 2\n"
          "ELSE\n"
          "    db 3\n"
          "ENDC\n",
          0x02);

    /* Only the first true branch is taken. */
    BYTES("IF 1\n"
          "    db 1\n"
          "ELIF 1\n"
          "    db 2\n"
          "ENDC\n",
          0x01);

    /* Conditions are expressions over symbols. */
    BYTES("DEF Feature EQU 1\n"
          "IF Feature\n"
          "    nop\n"
          "ELSE\n"
          "    halt\n"
          "ENDC\n",
          0x00);

    /* DEF() drives the standard include-guard idiom. */
    BYTES("IF !DEF(GUARD)\n"
          "DEF GUARD EQU 1\n"
          "    nop\n"
          "ENDC\n"
          "IF !DEF(GUARD)\n"
          "    halt\n"
          "ENDC\n",
          0x00);
    return 0;
}

static int nested_conditional_test(void)
{
    /* A false outer branch keeps the inner one from being assembled. */
    BYTES("IF 0\n"
          "IF 1\n"
          "    halt\n"
          "ENDC\n"
          "ENDC\n"
          "    nop\n",
          0x00);

    BYTES("IF 1\n"
          "IF 0\n"
          "    halt\n"
          "ELSE\n"
          "    db 5\n"
          "ENDC\n"
          "ENDC\n",
          0x05);
    return 0;
}

static int macro_conditional_test(void)
{
    /* A macro body can branch on its own arguments. */
    BYTES("MACRO Pick\n"
          "IF \\1\n"
          "    db $aa\n"
          "ELSE\n"
          "    db $bb\n"
          "ENDC\n"
          "ENDM\n"
          "    Pick 1\n"
          "    Pick 0\n",
          0xaa, 0xbb);

    /* And a macro can expand a REPT. */
    BYTES("MACRO Fill\n"
          "REPT \\1\n"
          "    db \\2\n"
          "ENDR\n"
          "ENDM\n"
          "    Fill 3, $5a\n",
          0x5a, 0x5a, 0x5a);
    return 0;
}

static int macro_error_test(void)
{
    ASSERT(insn_err("MACRO Broken\n"
                    "    nop\n") == 0); /* no ENDM */
    ASSERT(insn_err("REPT 2\n"
                    "    nop\n") == 0); /* no ENDR */
    ASSERT(insn_err("IF 1\n"
                    "    nop\n") == 0); /* no ENDC */
    ASSERT(insn_err("ENDC\n") == 0);
    ASSERT(insn_err("ENDM\n") == 0);
    ASSERT(insn_err("ENDR\n") == 0);
    ASSERT(insn_err("ELSE\n") == 0);
    ASSERT(insn_err("MACRO Dup\n"
                    "    nop\n"
                    "ENDM\n"
                    "MACRO Dup\n"
                    "    nop\n"
                    "ENDM\n") == 0);
    return 0;
}

void macro_test(void)
{
    ut_run(macro_basic_test);
    ut_run(macro_args_test);
    ut_run(macro_narg_test);
    ut_run(macro_shift_test);
    ut_run(macro_unique_label_test);
    ut_run(rept_test);
    ut_run(for_test);
    ut_run(interpolation_test);
    ut_run(conditional_test);
    ut_run(nested_conditional_test);
    ut_run(macro_conditional_test);
    ut_run(macro_error_test);
}
