#ifndef BLADE_WASM_H
#define BLADE_WASM_H
#include <stdint.h>
#include <stddef.h>

/* Flat CFG-SSA. Values start at 1; PHI inputs follow predecessor ID order.
   Ops after RET are wasm32 extensions.
   Memory indices are scaled by element size, except VLOAD's byte index. */
typedef uint64_t Word;
enum { NF = 4, NB = 16, NV = 192, FIELDS = 4 };
typedef enum {
    ARG, PHI, LIT, COPY, ADD, SUB, MUL, XOR, SHL, ADD32, ROR32,
    LOAD8, LOAD32, LOAD64, STORE64, GET, PUT, BOUNDS, CAN_INC,
    CALL, JMP, BLT, BEQ, RET,
    AND, OR, SHR, POPCNT, STORE8, STORE32, MEMCOPY, FILL,
    VLOAD, SPLAT8, SPLAT32, VEQ8, MASK8, VADD, VMUL, LANE, EQ32
} Op;
typedef struct { Op op; int v[3]; Word k; } Ins;
typedef struct { int n, id[NV]; } Block;
typedef struct { int n, nb; Block b[NB]; Ins ins[NV]; } Fn;
typedef struct { int n; Fn fn[NF]; } Module;

typedef struct {
    const char *name;       /* export fn[0] and memory */
    const uint8_t *data;   /* initial bytes at linear address zero */
    uint32_t bytes;
    int word64;            /* u64 mode; otherwise wrapping wasm32 words */
} WasmOptions;
typedef struct { unsigned functions, blocks, dead, stacked, loops, phis; } WasmStats;
/* Input must be well-typed SSA. Returns 0 for unsupported CFGs or exhausted output. */
size_t wasm_compile(const Module *m, WasmOptions opt, uint8_t *buf, size_t cap, WasmStats *stats);
#endif
