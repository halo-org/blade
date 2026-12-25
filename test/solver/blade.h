#ifndef BLADE_H
#define BLADE_H

#include <stdint.h>
#include <stdbool.h>

/* Topologically ordered fixed-width expressions. The final comparison is
 * universally quantified over the two inclusive unsigned input ranges. */
enum { CAP = 24, MAX_BITS = 12, MAX_BV = 8 };
enum WordOp {
    X, Y, LITERAL, SHL, SHR, ROL, ROR, DIV,
    ADD, SUB, MUL, AND, OR, XOR, CARRY, EQ, ULT, ULE
};
typedef struct { unsigned op, a, b; uint64_t imm; } Expr;
typedef struct { uint64_t lo, hi; } Range;
typedef struct { unsigned w, n; Range domain[2]; Expr code[CAP]; } BV;

enum Kind { NO_LEMMA, BOUNDS, REWRITE, BLAST, COUNTEREXAMPLE };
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
        uint64_t witness[2];
    };
} Cert;

typedef struct { int width, bit[64]; } Word;
/* PRED is a ranged implication over two words of circuit literals. A
   theorem over the whole domain lifts to a unit clause for any wiring. */
typedef struct { BV formula; Word arg[2]; } Predicate;

/* Bounded ground IR. A VC is the conjunction of its hypotheses, including
   the negated goal. Literals are signed node indices. Node 1 denotes true.
   Integer 0 is fixed to zero. Terms are in a separate uninterpreted sort. */
enum { N = 8192, H = 4096, Z = 128, T = 512, C = 65536, L = 524288, P = 524288 };
enum Op { INPUT, G_AND, G_XOR, DIFF, G_EQ, PRED };
typedef struct { int op, x, y, k; } Node;
/* f > 0: application f(x,y). guard != 0: if guard then x else y. */
typedef struct { int f, x, y, guard; } Term;
typedef struct {
    int n, nh, nz, nt, nb;
    Predicate bv[MAX_BV];
    Node node[N+1];
    Term term[T+1];
    int hyp[H], intern[1024], next[N+1];
} VC;

typedef struct Array {
    const struct Array *previous;
    int symbol, index, value;
} Array;

void init(VC *v);
bool well_formed(const BV *v);
int predicate(VC *v, BV formula, Word x, Word y);
int input(VC *v);
int both(VC *v, int p, int q);
int either(VC *v, int p, int q);
int parity(VC *v, int p, int q);
void assume(VC *v, int p);
int integer(VC *v);
int le(VC *v, int x, int y, int k); /* x - y <= k */
int fresh(VC *v);
int app(VC *v, int symbol, int x, int y);
int equal(VC *v, int x, int y);
Array array(int symbol);
Array store(const Array *previous, int index, int value);
int select_at(VC *v, const Array *a, int index);

Word bits(VC *v, int width);
Word literal(int width, uint64_t c);
Word band(VC *v, Word a, Word b);
Word bor(VC *v, Word a, Word b);
Word bxor(VC *v, Word a, Word b);
Word add(VC *v, Word a, Word b);
Word shift(Word a, int left);
int same(VC *v, Word a, Word b);
int ule(VC *v, Word a, Word b);
void range(VC *v, Word a, uint64_t lo, uint64_t hi);

enum { UNKNOWN, SAT, UNSAT };
/* Resolution: RES conflict-id [pivot reason-id]* 0. Arithmetic: FARKAS
   signed-edge+ 0. Equality: EUF disequality-id [merge]* 0. WORD node-id
   lifts lemmas[node.x] into a unit clause. IDs start at 1 in axioms()
   order, then one per proof record. */
enum { RES = 1, FARKAS, EUF, WORD };
enum { UNION = 1, READ, CONG };
typedef struct {
    int bit[N+1], value[T+1];
    int64_t z[Z];
} Model;
typedef struct {
    int verdict;
    Model model;
    Cert lemmas[MAX_BV];
    int len, trace[P];
} Result;
typedef struct { int decisions, conflicts, restarts, cycles, explanations; } Stats;

/* Input must be a well-formed, immutable VC from the constructors above.
   Fixed arenas: non-reentrant. solve() fails closed: solver exhaustion or
   a rejected model/proof returns UNKNOWN, never an unchecked verdict. */
void axioms(const VC *v, void (*put)(int size, const int *clause));
Stats solve(const VC *v, Result *out);
bool check(const VC *v, const Result *r);

#endif
