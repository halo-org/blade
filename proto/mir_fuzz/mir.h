#ifndef BLADE_FUZZ_MIR_H
#define BLADE_FUZZ_MIR_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(pred) do { \
    if (!(pred)) { \
        fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #pred); \
        abort(); \
    } \
} while (0)

enum { WORDS = 16, FUNCTIONS = 4, ROWS = 96, REGISTERS = ROWS + 2,
       MAX_TRIPS = 8, MAX_WORK = 100000 };
typedef uint64_t Word;
typedef unsigned Id;

/* Two parameters %0,%1, then one unique ID per row. IF and ELSE split
   dominance scopes; PHI takes a value from each predecessor. LOOP binds
   the current accumulator. NEXT supplies its backedge and the exit value.
   The loop counter is implicit and cannot be overwritten by MIR. */
typedef enum {
    CONST, ADD, SUB, MUL, XOR, SHL, SHR, ULT, MASK, LOAD, STORE, CALL,
    IF, ELSE, PHI, LOOP, NEXT, RET, OPS
} Op;
typedef struct { Op op; Id a, b; Word imm; } Row;
typedef struct { Id end; Row rows[REGISTERS]; } Function;
typedef struct { unsigned count; Function fn[FUNCTIONS]; } Program;
typedef struct { Word a, b, mem[WORDS]; } Input;
typedef struct { Word result, mem[WORDS]; } Output;
typedef enum { CORRECT, NARROW_MUL, SHIFT_32, SIGNED_LT, DEAD_STORE, EARLY_EXIT, MODES } Mode;
extern const char *const mode_name[MODES];

static inline unsigned arity(Op op)
{
    switch (op) {
    case CONST: case ELSE: return 0;
    case IF: case LOOP: case NEXT: case RET: case MASK: case LOAD: return 1;
    default: return 2;
    }
}

void generate(uint64_t seed, Program *p, Input *in);
bool valid(const Program *p);
unsigned size(const Program *p);
Id boundary(const Function *f, Id start);
void dump(const Program *p, const Input *in);
typedef void (*Trace)(void *ctx, Row row, Word a, Word b);
Output trace(const Program *p, const Input *in, Trace visit, void *ctx);
Output interpret(const Program *p, const Input *in);
Output execute(const Program *p, const Input *in, Mode mode);
bool differs(const Output *a, const Output *b);
void shrink(Program *p, const Input *in, Mode mode);

#endif
