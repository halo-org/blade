#ifndef BLADE_AGENT_H
#define BLADE_AGENT_H

#include "proof.h"

/* Caller-owned arenas. Module 0 is the root. Byte intervals are [start,end). */
enum { MODULES=16, ARGS=4, OPS=32, VARS=ARGS+OPS, TEXT=128, WIRE=4096 };
typedef char Name[NAMES];
typedef struct { unsigned n; Name item[IMPORTS]; } Names;
typedef struct {
    Name kind, dst, x, y;
    char op[3];
    unsigned a, b, dest; /* VARS + value encodes a literal */
    size_t start, end;
} Statement;
typedef struct {
    Name name, var[VARS];
    Names imports, axioms, effects;
    unsigned args, low[ARGS], high[ARGS], cases, vars, requires, count;
    Statement code[OPS];
} Unit;
typedef struct {
    const char *code;
    unsigned arg[ARGS], pc;
    char vc[TEXT], need[TEXT];
} Failure;

bool parse(Unit *, const uint8_t *, size_t);
/* False means an empty domain. A non-null code is the first failing VC. */
bool solve(const Unit *, Failure *);

typedef struct {
    const Unit *unit;
    const char *target;
    unsigned n, order[MODULES], sorted[MODULES], dep[MODULES][IMPORTS];
    Names effects;
    Digest policy, expected[MODULES], body[MODULES];
} Plan;
typedef struct {
    uint8_t iface[WIRE], proof[WIRE];
    size_t ni, np;
} Artifact;
typedef struct { Receipt receipts[MODULES]; } Cache;
typedef struct { bool hit[MODULES]; } Report;

const char *const *target_axioms(const char *target);
bool plan(Plan *, const Unit *, unsigned n, const char *target);
/* Lower the single-argument interval fragment to canonical BIF/1 and BPF/1.
 * The plan retains expected body and interface IDs, separate from the wire. */
bool lower(Plan *, Artifact *);
bool verify(const Plan *, const Artifact *, Cache *, Report *);

typedef enum { DIAG, GOAL, TYPE, EFFECTS, BOUNDS, MANIFEST, CACHE } Query;
/* MANIFEST needs a lowered plan. CACHE needs a successful verification report. */
bool emit(Buffer *, bool sexpr, Query, const Plan *, const Failure *, const Report *);
#endif
