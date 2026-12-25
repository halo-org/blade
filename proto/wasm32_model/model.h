#ifndef WASM32_MODEL_H
#define WASM32_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Finite profile: no imports, single-result functions, no block parameters,
 * at most one 64 KiB memory, one function export. Resource caps are not traps. */
enum { FUNCS=8, ARGS=8, LOCALS=32, OPS=512, LABELS=32, TABLE=16, STACK=128,
       PAGE=65536, CALLS=32, FUEL=100000 };
enum { ANY=0, I32=0x7f, I64=0x7e, V128=0x7b, VOID=0x40, SIMD=0x100 };
enum { UNREACH=0, NOP, BLOCK, LOOP, IF, ELSE, END=11, BR, BR_IF, BR_TABLE,
       RET, CALL, DROP=26, SELECT, GET=32, SET, TEE, CONST=65, CONST64 };

typedef struct { uint64_t lo, hi; } Value;
typedef struct { unsigned n, arg[ARGS], result; } Type;
typedef struct {
    unsigned op, imm;
    Value k;
    unsigned width;
    bool sign_extend;
    /* A branch points to an enclosing opener. Its verified stack base and
     * matching control delimiters define the branch continuation. */
    unsigned target[TABLE+1], base, result, end, alt;
} Instr;
typedef struct {
    Type sig;
    unsigned nlocals, locals[LOCALS], n;
    Instr code[OPS];
} Function;
typedef struct {
    unsigned n, entry, bytes;
    bool memory;
    Function fn[FUNCS];
} Module;
typedef enum { OK, UNREACHABLE, DIV_ZERO, OVERFLOW, OOB, LIMIT } Status;

bool decode(Module *, const uint8_t *, size_t);
bool body(Module *, unsigned, const uint8_t *, size_t);
Status execute(const Module *, const Value *, Value *);
#endif
