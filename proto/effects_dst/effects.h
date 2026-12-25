#ifndef EFFECTS_H
#define EFFECTS_H

#include <stddef.h>

/* Capability arguments are positional. Only the host can supply root slots. */
enum Effect {
    DISK = 1, NET = 2, CLOCK = 4, RNG = 8, HEAP = 16, SCHED = 32,
    ALL_EFFECTS = 63
};
enum { MAX_ARGS = 6, MAX_CALLS = 8, MAX_OPS = 64 };

typedef struct {
    unsigned target, argc, slot[MAX_ARGS];
    unsigned actor; /* 0: unconditional, otherwise match scheduler selection */
} Call;

typedef struct {
    unsigned effects, arity, params[MAX_ARGS];
    unsigned count;
    Call body[MAX_CALLS];
} Function;

/* Target IDs: sealed host operations, then user functions in dependency order. */
typedef struct {
    const unsigned *requires;
    size_t hosts;
    const Function *functions;
    size_t count;
} Program;

typedef struct { unsigned op, slot, actor; } Instruction;
typedef struct {
    size_t count;
    Instruction body[MAX_OPS];
} Plan;

enum Error {
    OK, BAD_SIGNATURE, BAD_TARGET, ARITY, UNBOUND, WRONG_CAP, UNDECLARED,
    NO_SCHEDULER, TOO_LARGE
};

enum Error check(const Program *p);
enum Error lower(const Program *p, const unsigned *root, size_t argc, Plan *out);

#endif
