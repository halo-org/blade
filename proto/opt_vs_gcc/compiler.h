#ifndef RELEASE_COMPILER_H
#define RELEASE_COMPILER_H
#include "internal.h"
#include "elf64.h"
#include "simd.h"

/* T24 encoder. R15=anonymous mapping; R14=sample count. SSA scratch
   pool excludes SP/BP/BX and R12..15, which survive all inline regions. */
enum { AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15 };
enum { MAX_CODE=8192, N_LABELS=128 };
typedef enum { QUICK, SCAN, DOT, SHA, WORKLOADS } Work;
typedef struct { unsigned offset, bytes; } Slice;
typedef struct {
    Work op;
    unsigned n, memory;
    Slice x, y;
} Loop;
typedef struct {
    Loop ir;
    unsigned step, guards;
    bool avx2;
    unsigned char lo[2][16], hi[2][16];
    unsigned chunks, offset[8];
} Plan;
typedef struct {
    XCode x;
    XFix fix[256];
    XLabel label[N_LABELS];
    unsigned next;
    Stats stats;
} Code;

static inline XLabel *label(Code *g) {
    assert(g->next < N_LABELS);
    XLabel *l = &g->label[g->next++];
    *l = (XLabel){0};
    return l;
}
static inline void bind(XCode *c, XLabel *l) { x_bind(c,l); }
static inline void jump(XCode *c, int cond, XLabel *l) { x_branch(c,cond,l,0); }
static inline void op(XCode *c, int ins, int d, int s) { x_alu(c,ins,64,d,xr(s),0); }
static inline void imm(XCode *c, int ins, int d, int32_t v) { x_imm(c,ins,64,xr(d),v); }
static inline void mov(XCode *c, int d, int s) { if (d != s) op(c,X_MOV,d,s); }
static inline void lit(XCode *c, int d, uint64_t v) {
    if (!v) x_alu(c,X_XOR,32,d,xr(d),0);
    else x_imm(c,X_MOV,v <= UINT32_MAX ? 32 : 64,xr(d),(int64_t)v);
}
static inline void load(XCode *c, int d, XRM m) { x_alu(c,X_MOV,64,d,m,0); }
static inline void store(XCode *c, XRM m, int s) { x_alu(c,X_MOV,64,s,m,1); }
static inline void align_code(XCode *c, unsigned n) {
    while (c->n % n && !c->error) x_simple(c,X_NOP);
}

Loop program(Work w, unsigned count);
bool same_lanes(const Plan *p);
bool schedule(Loop loop, bool avx2, Plan *plan);
bool release(Loop loop, bool avx2, Code *g, uint8_t *buf);
void mix(Code *g);
void pivot(Code *g);
void checksum(Code *g, bool bytes);
void quicksort(Code *g, const Plan *p);
void vector_loop(Code *g, const Plan *p);
void sha256(Code *g, const Plan *p);
#endif
