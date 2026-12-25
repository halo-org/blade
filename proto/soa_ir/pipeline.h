#ifndef BLADE_SOA_PIPELINE_H
#define BLADE_SOA_PIPELINE_H

#include <stdbool.h>
#include <stdint.h>

typedef uint32_t Id;
enum {
    SOURCE_LIMIT = 4 << 20, TOKEN_LIMIT = 1400000, NODE_LIMIT = 600000,
    FUNCTION_LIMIT = 8192, LOCAL_LIMIT = 128, DEPTH_LIMIT = 64
};

/* S3 experiment: one module, pure two-argument functions, one ensure,
 * typed lets, select and return. Bounds are metadata. This pass resolves
 * and preserves postconditions, it does not prove them.
 * Single ASCII punctuation tokens and binary operators use their byte value.
 * Expressions are pure. Arithmetic wraps at u32 and calls go to earlier
 * functions only, so even discarded expressions terminate without traps. */
enum Tag {
    END = 0, IDENT = 128, NUM, FN, LET, RETURN, TRUE, FALSE, SELECT,
    U32, BOOL, EQ, ARROW, ARG, CALL, MOD, USES, BOUNDS, STACK, STEPS,
    SPEC, ENSURE, RESULT
};

typedef struct {
    Id offset[TOKEN_LIMIT];
    uint8_t tag[TOKEN_LIMIT], length[TOKEN_LIMIT];
    Id count;
} Tokens;

/* span indexes a token. Operand IDs are local to a pool, not pointers.
 * extra holds a function ID for CALL or the false operand for SELECT. */
typedef struct {
    Id span[NODE_LIMIT], lhs[NODE_LIMIT], rhs[NODE_LIMIT], extra[NODE_LIMIT];
    uint8_t tag[NODE_LIMIT], type_id[NODE_LIMIT];
    Id count;
} Nodes;

typedef struct {
    Id name[FUNCTION_LIMIT], ast[FUNCTION_LIMIT + 1], mir[FUNCTION_LIMIT + 1];
    Id stack[FUNCTION_LIMIT], steps[FUNCTION_LIMIT];
    uint8_t result[FUNCTION_LIMIT];
    Id count;
} Functions;

typedef struct {
    const char *source;
    Tokens tok;
    Nodes ast, mir;
    Functions fn;
    Id globals[FUNCTION_LIMIT * 2];
    Id map[NODE_LIMIT]; /* AST -> MIR, then liveness and old -> new MIR */
    Id cursor, error_offset;
    const char *error;
} Pipeline;

/* Place this fixed-capacity arena in static storage, not on the stack.
 * Call stages in order. lex resets the pipeline for a new borrowed source.
 * On failure stop and inspect error and the source byte offset. */
bool lex(Pipeline *p, const char *source, Id size);
bool parse(Pipeline *p);
bool resolve(Pipeline *p);
void lower(Pipeline *p);
void dce(Pipeline *p);

#endif
