#ifndef BLADE_OPT_V2_H
#define BLADE_OPT_V2_H

#include <stdint.h>
#include <stddef.h>

/* MIR: u64 words (also used for pointers), wrapping arithmetic. Block 0
 * starts with up to three ARGs. PHI operands follow increasing predecessor
 * number. Each join has two predecessors. Fields belong to a private,
 * non-escaping aggregate per activation, initialized by the entry block.
 * Clients supply valid memory for LOAD/STORE, not inferred array lengths. */
typedef uint64_t Word;
typedef Word (*Entry)(Word, Word, Word);
enum { NF = 4, NB = 16, NV = 192, FIELDS = 4 };
typedef enum {
    ARG, PHI, LIT, COPY, ADD, SUB, MUL, XOR, SHL, ADD32, ROR32,
    LOAD8, LOAD32, LOAD64, STORE64, GET, PUT, BOUNDS, CAN_INC,
    CALL, JMP, BLT, BEQ, RET
} Op;
typedef struct { Op op; int v[3]; Word k; } Ins;
typedef struct { int n, id[NV]; } Block;
typedef struct { int n, nb; Block b[NB]; Ins ins[NV]; } Fn;
typedef struct { int n; Fn fn[NF]; } Module;

typedef struct {
    unsigned inlined, promoted, folded, reduced, common, hoisted, bounds,
             increments, dead, immediates, coalesced, spills, tail_jumps, cmovs, leas,
             hoisted_bounds, induction;
} Stats;
typedef struct {
    Entry run;
    void *mem;
    size_t bytes, capacity;
    Stats stats;
} Image;
typedef enum { DEV, RELEASE } Tier;

/* Cumulative stages, selectable for differential testing and measurement. */
typedef enum { LINEAR, TAIL, SELECT_LEA, LOOPS } Stage;
int compile_stage(const Module *m, Tier tier, Stage stage, Image *out);

int append(Fn *f, int b, Ins i);
int compile(const Module *m, Tier tier, Image *out);
void dispose(Image *out);

static inline Ins branch(Op op, int x, int y, int yes, int no) {
    return (Ins){op, {x, y}, (unsigned)(yes | (no << 8))};
}

#endif
