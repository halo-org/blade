#ifndef BLADE_BV_H
#define BLADE_BV_H
#include <stdint.h>

/* Topologically ordered fixed-width expressions. The final comparison is
 * universally quantified over the two inclusive unsigned input ranges. */
enum { CAP = 24, MAX_BITS = 12, BLOCKS = (1 << MAX_BITS)/64 };
enum Op {
    X, Y, LITERAL, SHL, SHR, ROL, ROR, DIV,
    ADD, SUB, MUL, AND, OR, XOR, CARRY, EQ, ULT, ULE
};
typedef struct { unsigned op, a, b; uint64_t imm; } Expr;
typedef struct { uint64_t lo, hi; } Range;
typedef struct { unsigned w, n; Range domain[2]; Expr code[CAP]; } VC;

enum Kind { UNKNOWN, BOUNDS, REWRITE, BLAST, COUNTEREXAMPLE };
enum Rule {
    REDUCE_SHIFT, MASK_DOWN, ALIGN_UP, ROT_INVERSE, ROT_SPLIT,
    WRAP_CANCEL, MUL_SHIFT, DIV_SHIFT, EXACT_DIV, OVERFLOW, NO_OVERFLOW
};
typedef struct { uint64_t lo, hi, zero, one; } Fact;
typedef struct {
    unsigned kind;
    union {
        Fact facts[CAP];
        unsigned rule;
        struct { unsigned bits[2]; uint64_t active[BLOCKS]; } plan;
        uint64_t witness[2];
    };
} Cert;

/* Pass a well-formed VC to solve. UNKNOWN means no certificate was found.
 * check validates both inputs; it accepts a witness only for a false VC. */
void solve(const VC *v, Cert *p);
int check(const VC *v, const Cert *p);
#endif
