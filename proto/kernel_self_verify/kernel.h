#ifndef BLADE_TINY_KERNEL_H
#define BLADE_TINY_KERNEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Formulas are canonical truth sets on two propositional atoms. Bit i
 * denotes truth under valuation i, with P the low and Q the high bit
 * of i. A is the conjunction of assumptions, J the pinned conclusion.
 * Neither is supplied by proof bytes. A |- J means A is a subset of J. */
enum { FALSE_SET = 0, P = 10, Q = 12, TRUE_SET = 15, STACK = 3 };

/* Each instruction occupies exactly one byte. The last five families
 * carry a formula in the low nibble. A proof finishes with exactly J
 * on the stack. No terminator, trailing data or unchecked axiom opcode. */
enum {
    HYP, TOP, DUP, DROP, SWAP, BOTH, EITHER, CONTRADICT,
    MP = 0x10,      /* a, (a -> f)  => f */
    INTRO = 0x20,   /* a            => (f -> a) */
    ABSURD = 0x30,  /* false        => f */
    MT = 0x40,      /* (f -> b), ~b => ~f */
    DS = 0x50       /* (a | f), ~a  => f */
};

/* As usual, non-null input designates n readable bytes. No heap, recursion
 * or external scratch. Any byte values (and an empty input) are allowed. */
bool accepts(const uint8_t *input, size_t n, uint8_t axioms, uint8_t judgment);

#endif
