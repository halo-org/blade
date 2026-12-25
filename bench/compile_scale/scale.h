#ifndef SCALE_H
#define SCALE_H
#include "../../grammar/tool/s1.h"

/* Closed S1 filter module ABI. Each kernel borrows a prefix of a private
   buffer (shared read or exclusive update), and a disjoint shared record.
   The entry calls them in declaration order and writes their u32 results. */
enum { FUNCTIONS=12000, VALUES=64, SAMPLES=128, GAIN=7, OFFSET=11 };
enum Mir { M_CONST, M_FIELD, M_AT, M_ADD, M_MUL, M_MASK, M_XOR, M_INIT,
           M_FOR, M_PUT, M_ACCUM, M_END, M_RET };
typedef struct {
    uint32_t name, count, length, limit[2], post, stack, heap, steps;
    uint32_t trips, invariant, decreases, loop, end, frame;
    /* Local value numbers with explicit accumulator and induction slots. */
    uint32_t imm[VALUES];
    uint8_t op[VALUES], a[VALUES], b[VALUES];
    int8_t location[VALUES]; /* register, or -(spill index+1) */
} Kernel;
typedef struct {
    Kernel fn[FUNCTIONS];
    unsigned count, mir, vcs, bytes;
} Module;

static inline uint32_t sample(uint32_t i) { return (i+17u)*UINT32_C(2654435761); }
int generate(unsigned n, const char *src, const char *oracle);
int parse_sse2(Tree *t, const char *source, size_t size);
int parse_avx2(Tree *t, const char *source, size_t size);
int lower(const Tree *tree, Module *m);
int prove(Module *m, int unroll);
int emit(Module *m, const char *output);
#endif
