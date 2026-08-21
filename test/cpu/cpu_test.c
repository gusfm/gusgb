#include <stdint.h>
#include <string.h>
#include "as/asm.h"
#include "clock.h"
#include "cpu.h"
#include "ut.h"

static uint8_t memory[0x10];

extern cpu_t CPU;

/* Register selectors for the checks below. */
typedef enum {
    REG_A,
    REG_F,
    REG_B,
    REG_C,
    REG_D,
    REG_E,
    REG_H,
    REG_L,
    REG_AF,
    REG_BC,
    REG_DE,
    REG_HL,
} reg_t;

void cpu_test(void);

static int get_cpu_reg(reg_t reg)
{
    switch (reg) {
        case REG_A:
            return CPU.reg.a;
        case REG_F:
            return CPU.reg.f;
        case REG_B:
            return CPU.reg.b;
        case REG_C:
            return CPU.reg.c;
        case REG_D:
            return CPU.reg.d;
        case REG_E:
            return CPU.reg.e;
        case REG_H:
            return CPU.reg.h;
        case REG_L:
            return CPU.reg.l;
        case REG_AF:
            return CPU.reg.af;
        case REG_BC:
            return CPU.reg.bc;
        case REG_DE:
            return CPU.reg.de;
        case REG_HL:
            return CPU.reg.hl;
        default:
            return -1;
    }
}

static int test_reg(const char *src, int reg, int val, int flags)
{
    memset(memory, 0, sizeof(memory));
    ASSERT(as_assemble(src, 0, memory, sizeof(memory), NULL) == 0);
    cpu_execute(memory[0]);
    ASSERT_EQ(val, get_cpu_reg(reg));
    ASSERT_EQ(flags, (int)CPU.reg.f);
    return 0;
}

static int adc_test(void)
{
    ASSERT(test_reg("adc a, a", REG_A, 0x00, FLAG_Z) == 0);
    ASSERT(test_reg("adc a, c", REG_A, 0xff, 0) == 0);
    return 0;
}

void cpu_test(void)
{
    cpu_init(NULL);
    CPU.reg.af = 0;
    CPU.reg.bc = 0x00ff;
    CPU.reg.de = 0xff00;
    CPU.reg.hl = 0xffff;
    ut_run(adc_test);
}
