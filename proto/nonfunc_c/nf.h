#ifndef BLADE_NONFUNC_H
#define BLADE_NONFUNC_H
#include <stdint.h>
#include <stddef.h>

/* Closed-world compiler profile. All storage, including the verifier's
   scratch space, has static bounds. Unsupported programs fail closed. */
enum { FN=12, OPS=96, RANK=16, SLOTS=16, TYPES=32, NODES=96, BYTES=384 };
typedef enum {
    OK, BAD_TYPE, NEGATIVE, BAD_MIR, NONDECREASING, UNBOUNDED, BAD_CODE,
    BAD_FRAME, BAD_CALL, INEXACT, OVERFLOW, STACK_LIMIT, WORK_LIMIT, HEAP_LIMIT,
    SECRET_BRANCH, SECRET_ADDRESS, SECRET_DIVIDE, BAD_LOG
} Error;

enum TypeTag { ATOM, REF, PRODUCT, SUM, ARROW };
typedef struct { uint8_t tag, a, b; } Type;
Error positive(const Type *nodes, size_t count, const uint8_t *defs, size_t n);

enum Reg { AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15,
           FLAGS, REGS };
enum Op {
    NOP, LITERAL, COPY, BIN, ZERO, COMPARE, SELECT, LOAD, DIVIDE, SPILL, RESTORE,
    BRANCH, JUMP, GUARD, CALL, ALLOC, WORK, RETURN
};
/* Destructive register MIR. BIN sets flags. BRANCH tests flags and either
   successor is possible. GUARD jumps to imm iff rank < d. CALL invokes
   function imm at rank-d. Static data LOADs read private data at s+t*8;
   SPILL/RESTORE access disjoint per-frame slots. */
typedef struct { uint8_t op, d, s, t; uint32_t imm; } Inst;
typedef struct {
    unsigned n, locals;
    uint16_t secret; /* ABI register mask */
    Inst code[OPS];
} Function;
typedef struct { unsigned n, rank; Function fn[FN]; } Program;
typedef struct { uint64_t stack, work, heap; } Cost;
typedef struct { Cost max[FN]; unsigned failed; } Report;
typedef struct { uint32_t r[REGS], local[SLOTS]; } Flow;
typedef struct { uint32_t out[REGS], branch, address, divide; } Transfer;
typedef struct { Transfer flow; Cost cost; } Summary;
typedef struct {
    Summary table[RANK+1][FN];
    Flow at[OPS];
    Cost tail[OPS];
    uint8_t reachable[OPS];
} Scratch;

Error analyze(const Program *p, int machine, Scratch *mem, Report *report);
Error fits(Cost actual, Cost declared);
/* Raw post-emission text, split on exact function boundaries. */
typedef struct { unsigned start, length; uint16_t secret; } Span;
Error decode(const uint8_t *text, size_t len, const Span *fn, size_t n, Program *out);

/* Internal passes; call analyze for validation and ordered composition. */
Error termination(const Program *p, uint8_t order[FN]);
Error taint(const Function *fn, unsigned id, unsigned rank, Scratch *mem);

enum Barrier { LOG=1, MARK=2, INSTALL=4, CLEAR=8, REPLAY=16, CLEAN=32, ALL_SYNC=63 };
typedef struct { unsigned commit, recovery, images; } Cuts;
Error wal(unsigned pages, unsigned barriers, Cuts *result);
#endif
