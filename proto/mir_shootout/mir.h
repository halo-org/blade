#ifndef MIR_H
#define MIR_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// Acyclic, single-assignment expressions with immutable memory. Every index
// starts at 1. Only ADD and LOAD are partial, even if their result is unused.
typedef uint32_t Id;
typedef enum {
    DEAD, X, Y, LIT, XOR, AND, ADD, LOAD,
    IF, ELSE, END, RET, BLOCK, BR, JUMP, JOIN, YIELD,
    START, YES, NO, REGION, PHI, OPS
} Op;
typedef struct { Op op; Id a, b; } Expr;
typedef struct { Id n, diamonds; Expr *ops; } Source;
typedef struct { Id n; void *rows; } Ir;

#define CHECK(x) do { if (!(x)) {     fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);     abort(); } } while (0)

void *alloc(size_t n, size_t width);
Ir make_ir(Id n, size_t width);
const char *name(Op op);

// Branch targets, constants and control edges are not value uses.
static inline unsigned arity(Op op) {
    switch (op) {
    case XOR: case AND: case ADD: case PHI: return 2;
    case LOAD: case IF: case ELSE: case END: case RET:
    case BR: case JUMP: case YIELD: return 1;
    default: return 0;
    }
}
static inline Expr rename_uses(Expr e, const Id *map) {
    unsigned n = arity(e.op);
    if (n) e.a = map[e.a];
    if (n == 2) e.b = map[e.b];
    return e;
}

// Shared value table with reversible insertions for lexical/dominator scopes.
typedef struct { Id pinned, prev; } Entry;
typedef struct {
    Id *rep, *buckets, *trail, top, mask;
    const char *rows;
    size_t width;
    Entry *entries;
    bool *live;
} Gvn;
Gvn begin(Ir ir, size_t width);
void finish(Gvn *g);
void number(Gvn *g, Id id, Expr *e, Id pinned);
void restore(Gvn *g, Id snapshot);
static inline void mark(Gvn *g, Expr e) {
    unsigned n = arity(e.op);
    if (n) g->live[e.a] = true;
    if (n == 2) g->live[e.b] = true;
}
static inline bool checked(Op op) { return op == ADD || op == LOAD; }
static inline void sweep(Gvn *g, Id i, Expr *e) {
    if (g->live[i] || checked(e->op)) mark(g, *e);
    else *e = (Expr){0};
}

// Each obligation has a symbolic path predicate. Symbol 0 denotes true.
typedef struct { Expr e; Id selector; } Symbol;
typedef struct { Op kind; Id path, a, b; } Check;
typedef struct {
    Id *ref, len, count, cap, result;
    Symbol *terms;
    Check *checks;
} Vc;
Vc proof(Id n);
Id symbol(Vc *v, Op op, Id a, Id b, Id selector);
void bind(Vc *v, Id id, Expr e, Id path);
void dump_vc(const Vc *v);
void free_vc(Vc *v);

// A two-address, virtual-register x86 subset with explicit flag tests.
typedef enum {
    LABEL, MOV_X, MOV_Y, MOV_IMM, MOV, XOR32, AND32, ADD32, JC_TRAP,
    CMP_LEN, JAE_TRAP, MOV_MEM, TEST, JZ, JMP, RETURN
} Opcode;
typedef struct { Opcode op; Id dst, src; } Inst;
typedef struct { Id len, cap, regs; Inst *ins; Id *labels; } Code;
Code machine(Id n);
void emit(Code *m, Opcode op, Id dst, Id src);
void select_op(Code *m, Id dst, Expr e);
void dump_code(const Code *m);
void free_code(Code *m);

typedef struct { uint32_t x, y, len; const uint32_t *table; } Input;
typedef struct { bool ok; uint32_t out; } Result;
Result execute(const Code *m, Input in);
Result evaluate(const Vc *v, Input in);

typedef struct {
    const char *name, *extra;
    size_t width;
    Ir (*build)(const Source *s);
    void (*optimize)(Ir ir);
    Vc (*vcgen)(Ir ir);
    Code (*lower)(Ir ir);
} Design;
extern const Design cfg, anf, sea;
void dump_ir(FILE *out, const Design *d, Ir ir);
Ir read_ir(FILE *in, const Design *d);

#endif
