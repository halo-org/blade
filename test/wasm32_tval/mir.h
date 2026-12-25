#ifndef BLADE_TVAL_H
#define BLADE_TVAL_H
#include "model.h"

/* Flat CFG with simultaneous block arguments. IDs 1..slots denote this
   block's parameters. Other IDs are slots+1+row index and are block-local.
   Memory is threaded through loads and stores in row order. */
enum { SLOTS=8, BLOCKS=12, ROWS=96, IDS=SLOTS+ROWS+1, BINARY=4096 };
enum { LOAD32=0x28, LOAD8=0x2d, STORE32=0x36, EQZ=0x45, LTU=0x49,
       GES=0x4e, GEU=0x4f, ADD=0x6a, SUB, MUL, DIVS, DIVU, AND32=0x71,
       XOR32=0x73, ROTR=0x78, DIVS64=0x7f, DIVU64, VLOAD=SIMD,
       VSTORE=SIMD+11, ADD4=SIMD+174 };
typedef struct { uint64_t lo, hi; } Range;
typedef struct { unsigned op, a, b; uint64_t imm; } Row;
typedef struct {
    unsigned first, count, term, arg, yes, no, out[SLOTS];
    Range inv[SLOTS];
} Basic;
typedef struct {
    unsigned args, result, slots, type[SLOTS], nb, n;
    Range pre[SLOTS];
    Basic block[BLOCKS];
    Row row[ROWS];
} Mir;

/* One decoded PC per block and SSA row, in that order. No trusted
   predicates, memory sizes, or immediates are supplied by the producer. */
typedef struct { uint16_t pc[BLOCKS+ROWS]; } Proof;
size_t derive(const Mir *, const uint8_t *, size_t, Proof *);
bool check(const Mir *, const uint8_t *, size_t, const Proof *, size_t);
bool safe(const Mir *, unsigned bytes);
#endif
