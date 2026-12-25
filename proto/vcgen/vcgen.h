#ifndef BLADE_VCGEN_H
#define BLADE_VCGEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* Checked i32 MIR: x and an immutable buffer of length n (fixed arrays
 * constrain n in requires). Each non-entry block binds two i32 arguments
 * p, q simultaneously. Instructions name successive block-local registers.
 * Contracts and ranks use mathematical integers, not wrapping arithmetic. */
enum { BLOCKS = 12, INSTS = 12, CLAUSES = 5, RET = -1 };
enum { LITERAL = 1, X, N, P, Q, RESULT, LOCAL };
typedef struct { int reg; int32_t imm; } Ref;
typedef enum {
    END, ADD, SUB, MUL, DIV, REM, SHL, SHR, LOAD, SLICE,
    EQ, NE, LT, GE, LE, GT, AND, CONST, VAR
} Op;
/* DIV and REM use truncating divmod. SHL is checked multiplication by
 * 2^b; SHR rounds down. LOAD a reads buffer[a]; SLICE a b returns the
 * length of the half-open subslice [a,b). Zero-initialize unused slots. */
typedef struct { Op op; Ref a, b; } Inst;
typedef struct { Op rel; Ref a, b; int32_t offset; } Pred; /* a rel b + offset */
typedef struct { int to; Ref p, q; } Edge; /* RET returns p */
typedef struct {
    Pred invariant[CLAUSES]; /* nonempty marks a loop cutpoint */
    Ref high, low;           /* variant = high - low at a cutpoint */
    Inst code[INSTS];
    Pred branch;             /* absent: unconditional yes */
    Edge yes, no;
} Block;
typedef struct {
    const char *name;
    Pred requires[CLAUSES], ensures[CLAUSES];
    int count;
    Block block[BLOCKS];
} Function;

/* Immutable term DAG after generation. Each implication is universally
 * quantified over x,n, the buffer and (for an inductive step) fresh p,q.
 * Arithmetic nodes denote integer operations; earlier safety checks occur
 * to the left in the short-circuit conjunction of hypotheses. */
typedef enum {
    RANGE, NONZERO, SHIFT, INDEX, WINDOW, INIT, PRESERVE, NONNEG, DECREASE, POST
} Kind;
typedef struct { int block, pc, clause; Kind kind; } Site;
typedef int Id;
typedef struct { Op op; Id a, b; } Term;
/* Keep even reflexive and assumed obligations for auditing, marking
 * them syntactic so the dump can omit them from the residual proof set. */
typedef struct { Site site; Id path, goal; bool syntactic; } VC;
enum { TERMS = 1024, GOALS = 256, CACHE = TERMS * 2 };
typedef struct {
    Term term[TERMS];
    VC vc[GOALS];
    int terms, count;
    /* Generation scratch. */
    uint16_t cache[CACHE];
    int visits;
} Plan;

/* Forward edges, except backedges to a declared loop header. Distinct
 * headers must be encountered in increasing order (no nested loops).
 * On malformed MIR or storage exhaustion no partial plan is returned. */
bool generate(const Function *, Plan *);
void dump(FILE *, const Plan *);
const char *kind_name(Kind);

/* Concrete buffers are represented by a periodic pair, even/odd. A miss
 * (including fuel exhaustion) is never a proof. Replay takes validated MIR. */
typedef struct { int32_t x, n, even, odd; } Input;
typedef struct {
    Input input;
    int32_t p, q; /* state at most recent cutpoint */
    Site site;
    int64_t lhs, rhs;
} Witness;
typedef enum { EXCLUDED, RETURNED, FUEL, VIOLATION } Outcome;
Outcome replay(const Function *, Input, unsigned fuel, Witness *);
/* Evaluate implications in one model, optionally filtering by source site.
 * Returns the first falsified index, or -1. */
int refute(const Plan *, Input, int32_t p, int32_t q, const Site *filter);
typedef struct {
    Witness witness;
    unsigned tried, ran, exhausted, uncertain;
} Feedback;
bool find_bug(const Function *, const Plan *, uint32_t seed, Feedback *);

#endif
