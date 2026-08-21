#ifndef TEST_AS_ASM_H
#define TEST_AS_ASM_H

#include <stddef.h>
#include <stdint.h>

/*
 * Assemble `src` and copy the resulting bytes into `out`. Returns the number
 * of errors; 0 means the source assembled cleanly. When `quiet` is set,
 * diagnostics are counted but not printed, which keeps the expected-failure
 * cases from flooding the test output.
 */
int as_assemble(const char *src, int quiet, uint8_t *out, size_t outcap, size_t *outlen);

/*
 * Assemble a single instruction and compare the first bytes against
 * `expected`, read as a little-endian value the way the byte stream reads.
 * Returns 0 when the encoding matches.
 */
int insn_is(const char *src, unsigned long expected);

/* Assemble `src` and require that it fails. Returns 0 when it does. */
int insn_err(const char *src);

/* Assemble `src` and compare the whole output against `want`. */
int asm_bytes_are(const char *src, const uint8_t *want, size_t nwant);

#endif /* TEST_AS_ASM_H */
