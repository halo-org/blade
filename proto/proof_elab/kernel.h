#ifndef BLADE_PROOF_KERNEL_H
#define BLADE_PROOF_KERNEL_H

#include <stddef.h>
#include <stdint.h>

/* Only the compiled statements can supply terms. A certificate cannot
   introduce a variable, hypothesis, definition, or goal of its own. */
typedef uint16_t Id;
enum Kind {
    INVALID, NUM, X, Y, Z, A, B, C, SUCC, ADD, SUB, MUL, HALF, CAT, CONS,
    LEN, COUNT, HIT, BAND, BOR, EQ64, EQ, LE, IMP, BOTH
};
typedef struct { enum Kind kind; Id a, b; uint64_t value; } Term;
enum { TERMS = 256, FACTS = 20, MAX_PROOF = 4096 };
extern Term terms[TERMS];
Id mk(enum Kind kind, Id a, Id b);
Id number(uint64_t value);
extern const char *const names[];
extern const size_t theorem_count;
Id statement(size_t i);

/* One byte per kernel step. USE+i adds one valid nonnegative linear
   combination summand; REDUCE+i rewrites one preorder-indexed subterm. */
enum Rule {
    INTRO = 1, SPLIT, INDUCT_X, REFL, ANTISYM, BIT_CASES,
    CLOSE, CLOSE_DOUBLE, USE = 32, REDUCE = 128
};
typedef struct { int64_t c[TERMS]; } Poly;
typedef struct { Poly goal, fact[FACTS]; unsigned n, visited; } System;

int start(size_t theorem);
Id target(void);
Id reduct(Id term);
int constraints(System *sys);
int sufficient(const Poly *goal, const Poly *sum, int scale);
int step(uint8_t opcode);
int verify(const uint8_t *proof, size_t n);

#endif
