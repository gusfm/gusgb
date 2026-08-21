#include "ut.h"

struct ut unit_test;

void lex_test(void);
void expr_test(void);

int main(void)
{
    lex_test();
    expr_test();
    ut_result();
    return 0;
}
