#ifndef BLADE_BIDIR_H
#define BLADE_BIDIR_H

#include <stddef.h>
#include <stdint.h>

/* One wide representation for all physical endpoints, including u64::MAX. */
__extension__ typedef __int128 Int;
typedef enum {
    INFER, U8, U16, U32, U64, I8, I16, I32, I64, STRUCT, ENUM, SLICE, CAP
} Kind;
typedef struct {
    Kind kind;
    unsigned id; /* nominal ID, slice element kind or single capability bit */
    Int lo, hi;  /* inclusive scalar range or slice length */
} Type;
Type full(Kind); /* integer machine range */

enum { DISK = 1, NET = 2, CLOCK = 4, RNG = 8, HEAP = 16, SCHED = 32,
       EFFECTS = 63, DECLARED = 64 };
enum { PARAMS = 8, FIELDS = 8, VARIANTS = 32, LOCALS = 512, DEPTH = 128 };
typedef struct {
    Kind kind; /* named record with scalar fields or fieldless enum */
    unsigned count;
    Type field[FIELDS];
} Decl;
typedef enum { VALUE, SHARED, UNIQUE } Mode;
typedef struct { Type type; Mode mode; } Param;
typedef struct {
    Type result;
    unsigned effects; /* DECLARED | mask; DECLARED alone means explicitly pure */
    uint64_t work;    /* structural cost bound, including called signatures */
    unsigned arity;
    Param param[PARAMS];
} Signature;

/* Name-resolved prefix AST. Locals are numbered parameters first, followed
 * by LET/borrow destinations in source order. No sharing/backreferences to
 * expressions. Children follow immediately, e.g. LET ADD GET(0) LIT(1).
 * Each executed AST node costs one work unit, plus callee budgets. */
typedef enum {
    LET,                       /* annotation (INFER for synthesis), initializer */
    BORROW, BORROW_MUT, END_LOAN, /* a: owner (END_LOAN: loan ID) */
    STORE,                     /* a: exclusive slice loan; index, value */
    RETURN,                    /* one expression, must be last */
    LIT,                       /* a: integer kind or INFER; number */
    GET, MOVE, LENGTH, AT,     /* a: local; AT also takes index expression */
    FIELD,                     /* a: record local, b: field */
    ADD, SUB, MUL,             /* two operands */
    PACK, TAG,                 /* expected nominal; a: field count or variant */
    MATCH, ARM,                /* a: arm count; scrutinee, (ARM(tag), expr)* */
    CALL, PASS,                /* a: callee, b: argc; PASS(local) for loan/cap */
    READ_CLOCK, RANDOM_BYTE    /* sealed host reads; a: explicit cap slot */
} Op;
typedef struct {
    Op op;
    unsigned a, b;
    union { Type annotation; Int number; };
} Node;
typedef struct { Signature sig; const Node *ast; size_t nodes; } Function;
typedef struct {
    const Decl *decl;
    size_t types;
    const Function *fn;
    size_t count;
} Module;

typedef enum {
    OK, BAD_DECL, SIGNATURE, EFFECT, WORK, SYNTAX, LIMIT, AMBIGUOUS, MISMATCH,
    BOUND, ARITY, PATTERN, CAPABILITY, UNKNOWN, MOVED, ALIAS, NEED_MOVE
} Error;
typedef struct {
    Error error;
    size_t function, node;
    size_t lines, visited; /* function headers + statements, expression/stmt nodes */
} Report;
Report check_module(const Module *);

#endif
