#ifndef BLADE_SHOOTOUT_MIR_H
#define BLADE_SHOOTOUT_MIR_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// SSA values are numbered by instruction, starting at one. A phi's two
// arguments follow predecessor order. No critical edge has implicit copies.
enum { N = 4096, B = 32, W = N / 64 };
typedef enum {
    ARG, IMM, PHI, ADD, SUB, XOR, AND, OR, IMUL, SHR, ROR, SHL, MUL, DIV,
    LOAD, CALL, STORE, BR, JMP, RET
} Op;
typedef struct { Op op; int x, y, imm; } Inst;
typedef struct { uint64_t bits[W]; } Set;
typedef struct {
    int first, body, last, ns, np, pred[2], succ[2], idom, depth;
    uint32_t dom;
} Block;

enum { AX, CX, DX, DI, SI, R8, R9, BX, R12, R13, R14, R15, K, T0 = K, T1, MEM };
#define BIT(i) (1u << (i))
enum { ALL = BIT(K)-1, CALLER = BIT(BX)-1, SAVED = ALL ^ CALLER };
static inline unsigned clobber(Op op) {
    if (op == CALL) return CALLER;
    if (op == DIV || op == MUL) return BIT(AX) | BIT(DX);
    if (op == SHL) return BIT(CX);
    return 0;
}
static inline bool tied(Op op) { return op >= ADD && op <= SHL; }
static inline bool commutes(Op op) { return tied(op) && op != SUB && op != SHL && op != SHR && op != ROR; }
static inline int slot(int v) { return MEM + v; }

extern int n, nb, words;
extern Inst ir[N];
extern Block block[B];
extern Set after[N], before[N];
extern unsigned legal[N], weight[N], density[N];
extern int hint[N];
static inline void put(Set *s, int v) { s->bits[v/64] |= UINT64_C(1) << (v%64); }
static inline void drop(Set *s, int v) { s->bits[v/64] &= ~(UINT64_C(1) << (v%64)); }
static inline bool has(const Set *s, int v) { return (s->bits[v/64] >> (v%64)) & 1; }
#define EACH(v, set) for (int w_##v = 0; w_##v < words; ++w_##v) \
    for (uint64_t m_##v = (set).bits[w_##v]; m_##v; m_##v &= m_##v - 1) \
        for (int v = 64*w_##v + __builtin_ctzll(m_##v); v >= 0; v = -1)

// A row is a split range; allocators with whole-value homes share row 0.
extern int16_t homes[N][N];
extern int region[N];
static inline int home(int p, int v) { return homes[region[p]][v]; }
static inline int choose(unsigned avail, int preferred, int v) {
    if (preferred >= 0 && preferred < K && (avail & BIT(preferred))) return preferred;
    return avail ? __builtin_ctz(avail) : slot(v);
}
static inline int phi_source(int p, int b, int from) {
    return block[b].pred[0] == from ? ir[p].x : ir[p].y;
}

void prepare(void);
void build(int which);
void stress(unsigned seed);
extern const char *const names[];
void linear(void);
void color(void);
void tree(void);

typedef struct { int stores, loads, moves, saves; } Stats;
bool lower(Stats *stats, bool verify);
void negative_tests(void);
#endif
