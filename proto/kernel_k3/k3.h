#ifndef BLADE_K3_H
#define BLADE_K3_H

#include <stddef.h>
#include <stdint.h>

enum { K3_MAX = 32, K3_STACK = 64, K3_DIM = 3, K3_CARRIES = 3,
       K3_INPUTS = 4, K3_NEG = 128, K3_FALSE = 255 };

/* Indices are zero based. Objects and propositions are fresh by index. */
enum { K3_OBJ = 1, K3_APP }; /* APP(symbol, earlier object) */
typedef struct { uint8_t op, symbol, arg; } K3Object;

enum { K3_VAR = 1, K3_CONST, K3_NOT, K3_XOR, K3_AND, K3_OR,
       K3_ADD, K3_SUB, K3_DOUBLE };
typedef struct {
    uint8_t op, a, b; /* VAR(input number) or op(earlier word indices) */
    uint64_t constant;
} K3Word;

enum { K3_PROP = 1, K3_EQ, K3_PRED, K3_GE, K3_WORD_EQ, K3_FLAG_EQ };
typedef struct {
    uint8_t op, a, b; /* PRED(symbol, object); FLAG_EQ compares carry/borrow */
    int32_t linear[2*K3_DIM + 1]; /* GE: c + a.x + b.x' >= 0 over Z */
} K3Atom;

typedef struct { uint32_t pos, neg; } K3Clause; /* bitsets of atom IDs */
typedef struct {
    uint8_t objects, words, atoms, hyps;
    K3Object obj[K3_MAX];
    K3Word word[K3_MAX];
    K3Atom atom[K3_MAX];
    K3Clause hyp[K3_MAX], goal;
    /* Nonzero split means induction: hyp[:split] |- goal(x), then
     * goal(x), hyp[split:] |- atom[next] = goal(x'). */
    uint8_t split, next;
} K3Goal;

typedef struct {
    K3Clause stack[K3_STACK], saved[K3_STACK];
    uint8_t slot[K3_MAX];
    uint64_t lane[K3_MAX];
} K3Arena;

/* Each instruction and operand is one byte. No proof-supplied axioms.
 * HYP i, SAVE (pop), LOAD i, STEP (close base), IH (step only),
 * RES pivot, RUP n k literal[k], FARKAS literal n weight[n],
 * REFL/SYM/TRANS/CONG/SUBST result, BLAST result invariant.
 * RUP and FARKAS consume n clauses in push order. Literals encode
 * atom | K3_NEG for negation; K3_FALSE is the empty Farkas goal. */
enum { K3_HYP = 1, K3_SAVE, K3_LOAD, K3_STEP, K3_IH, K3_RES, K3_RUP,
       K3_FARKAS, K3_REFL, K3_SYM, K3_TRANS, K3_CONG, K3_SUBST, K3_BLAST };

/* Returns instruction count or zero on rejection. The caller binds the
 * theorem independently of the proof and provides disjoint scratch. */
int k3_decode(K3Goal *g, const uint8_t *wire, size_t n);
size_t k3_check(const K3Goal *g, const uint8_t *proof, size_t len, K3Arena *arena);
#endif
