#include "ut.h"

struct ut unit_test;

extern void cpu_test(void);

int main(void)
{
    cpu_test();
    ut_result();
    return 0;
}
