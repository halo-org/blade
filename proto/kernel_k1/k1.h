#ifndef BLADE_K1_H
#define BLADE_K1_H

#include <stddef.h>
#include <stdint.h>

/* Wire: 'K' 1 n, n closed definitions, goal type, inhabitant; no suffix.
 * Prefix opcodes. TYPE, VAR (de Bruijn index) and DEF take one byte,
 * LIT takes eight little-endian bytes. All other operands are terms. */
enum K1Op {
    TYPE = 1, VAR, DEF,
    PI, LAM, APP,               /* domain body | function argument */
    EQ, REFL, SUBST,            /* A x y | x | predicate equality evidence */
    IND, ZERO, SUCC, CONS, REC, /* signature | T | n | tail head | P z s n */
    WORD, BIT, LIT, ADD, XOR, SHL1, CARRY, ULT, MSB, DECIDE
};

enum { K1_NODES = 4096, K1_DEPTH = 128 };
typedef uint16_t Id;
typedef struct {
    uint64_t arg;
    Id a, b, c, d;
    unsigned op, free_vars;
} Node;
typedef struct { Id term, type; } Judgment;
typedef struct {
    Node nodes[K1_NODES];
    Id index[2 * K1_NODES], context[K1_DEPTH];
    Judgment defs[256];
    const uint8_t *input;
    size_t size, pos, goal_end;
    unsigned count, terms, ndefs, fuel, failed;
} K1;

/* Reusable caller-owned storage. On success [0,goal_end) is the exact
 * statement (including definitions) to pin against the intended theorem. */
int k1_check(K1 *k, const uint8_t *wire, size_t size);
#endif
