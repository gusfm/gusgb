#include "ut.h"

struct ut unit_test;

void lex_test(void);
void expr_test(void);
void insn_test(void);
void directive_test(void);
void image_test(void);
void macro_test(void);

int main(void)
{
    lex_test();
    expr_test();
    insn_test();
    directive_test();
    image_test();
    macro_test();
    ut_result();
    return 0;
}
