#include "k3.h"

#define POS(id) (UINT32_C(1) << (id))
#define VAR(id) { .op = K3_VAR, .a = (id) }
#define WORD(kind, x, y) { .op = (kind), .a = (x), .b = (y) }
#define ATOM(kind, x, y) { .op = (kind), .a = (x), .b = (y) }
#define GE(...) { .op = K3_GE, .linear = { __VA_ARGS__ } }
#define COUNT(xs) (sizeof(xs) / sizeof((xs)[0]))

/* P, P -> Q, Q -> R, Q -> S, R & S -> T |- T. Reuse Q. */
static const K3Goal resolution = {
    .atoms = 5, .hyps = 5,
    .atom = {{.op=K3_PROP}, {.op=K3_PROP}, {.op=K3_PROP}, {.op=K3_PROP}, {.op=K3_PROP}},
    .hyp = {{1,0}, {2,1}, {4,2}, {8,2}, {16,12}}, .goal = {16,0}
};
static const uint8_t resolve[] = {
    K3_HYP,0, K3_HYP,1, K3_RES,0, K3_SAVE,
    K3_LOAD,0, K3_HYP,2, K3_RES,1, K3_LOAD,0, K3_HYP,3, K3_RES,1,
    K3_HYP,4, K3_RES,3, K3_RES,2
};

/* Implication transitivity over a chain, as a single RUP addition. */
static const K3Goal implication = {
    .atoms = 4, .hyps = 3, .atom = {{.op=K3_PROP}, {.op=K3_PROP}, {.op=K3_PROP}, {.op=K3_PROP}},
    .hyp = {{2,1}, {4,2}, {8,4}}, .goal = {8,1}
};
static const uint8_t rup[] = {K3_HYP,0, K3_HYP,1, K3_HYP,2, K3_RUP,3,2,K3_NEG,3};

/* b=a, b=c, P(h(f(a))) |- P(h(f(c))). */
static const K3Goal predicate = {
    .objects = 7, .atoms = 8, .hyps = 3,
    .obj = {{.op=K3_OBJ}, {.op=K3_OBJ}, {.op=K3_OBJ}, {K3_APP,7,0}, {K3_APP,7,2},
            {K3_APP,8,3}, {K3_APP,8,4}},
    .atom = {ATOM(K3_EQ,1,0), ATOM(K3_EQ,0,1), ATOM(K3_EQ,1,2),
             ATOM(K3_EQ,0,2), ATOM(K3_EQ,3,4), ATOM(K3_EQ,5,6),
             ATOM(K3_PRED,9,5), ATOM(K3_PRED,9,6)},
    .hyp = {{1,0}, {4,0}, {64,0}}, .goal = {128,0}
};
static const uint8_t substitute[] = {
    K3_HYP,0, K3_SYM,1, K3_HYP,1, K3_TRANS,3, K3_CONG,4, K3_CONG,5,
    K3_HYP,2, K3_SUBST,7
};

/* Induct on the number of loop iterations. Initial i<=0 and left<=len;
   i'<=i+1, left'<=left-1, len'>=len preserve i+left<=len. */
static const K3Goal invariant = {
    .atoms = 7, .hyps = 5, .split = 2, .next = 6,
    .atom = {GE(0,-1), GE(0,0,-1,1), GE(0,-1,-1,1), GE(1,1,0,0,-1),
             GE(-1,0,1,0,0,-1), GE(0,0,0,-1,0,0,1), GE(0,0,0,0,-1,-1,1)},
    .hyp = {{1,0}, {2,0}, {8,0}, {16,0}, {32,0}}, .goal = {4,0}
};
static const uint8_t induct[] = {
    K3_HYP,0, K3_HYP,1, K3_FARKAS,2,2,1,1, K3_STEP,
    K3_IH, K3_HYP,2, K3_HYP,3, K3_HYP,4, K3_FARKAS,6,4,1,1,1,1
};

/* x>=y, 2y>=z, 2x<z |- false, via weights 2:1:1. */
static const K3Goal arithmetic = {
    .atoms = 3, .hyps = 3,
    .atom = {GE(0,1,-1), GE(0,0,2,-1), GE(0,2,0,-1)},
    .hyp = {{1,0}, {2,0}, {0,4}}
};
static const uint8_t bounds[] = {
    K3_HYP,0, K3_HYP,1, K3_HYP,2, K3_FARKAS,K3_FALSE,3,2,1,1
};

/* Derive a bound by resolving a guarded inequality and use the result
   to discharge a Boolean postcondition. */
static const K3Goal mixed = {
    .atoms = 4, .hyps = 3,
    .atom = {GE(0,1,-1), GE(0,0,1,-1), GE(0,1,0,-1), {.op=K3_PROP}},
    .hyp = {{1,0}, {2,1}, {8,4}}, .goal = {8,0}
};
static const uint8_t guard[] = {
    K3_HYP,0, K3_SAVE, K3_LOAD,0, K3_LOAD,0, K3_HYP,1, K3_RES,0,
    K3_FARKAS,2,2,1,1, K3_HYP,2, K3_RES,2
};

/* Overflow iff (x+y) <u x iff (UINT64_MAX-x) <u y. Unsigned less-than
   is subtraction's final borrow. All three carries agree at every cut. */
static const K3Goal overflow = {
    .words = 6, .atoms = 2,
    .word = {VAR(0), VAR(1), WORD(K3_ADD,0,1), WORD(K3_SUB,2,0),
             WORD(K3_NOT,0,0), WORD(K3_SUB,4,1)},
    .atom = {ATOM(K3_FLAG_EQ,3,5), ATOM(K3_FLAG_EQ,2,3)}, .goal = {1,0}
};
static const uint8_t carries[] = {K3_BLAST,0,0x81};

/* lea.S: SIB (no base, RDI*2, disp32=0) and (RDI, RDI*1). */
static const K3Goal x86 = {
    .words = 3, .atoms = 1,
    .word = {VAR(0), WORD(K3_DOUBLE,0,0), WORD(K3_ADD,0,0)},
    .atom = {ATOM(K3_WORD_EQ,1,2)}, .goal = {1,0}
};
static const uint8_t scale[] = {K3_BLAST,0,0x09};

static const K3Goal reflexive = {
    .objects = 1, .atoms = 1, .obj = {{.op=K3_OBJ}},
    .atom = {ATOM(K3_EQ,0,0)}, .goal = {1,0}
};
static const uint8_t refl[] = {K3_REFL,0};

typedef struct {
    const char *name;
    const K3Goal *goal;
    const uint8_t *proof;
    size_t size;
} Fixture;
#define EXAMPLE(g, proof) { #g, &(g), proof, sizeof(proof) }
static const Fixture examples[] = {
    EXAMPLE(resolution, resolve), EXAMPLE(implication, rup),
    EXAMPLE(predicate, substitute), EXAMPLE(reflexive, refl),
    EXAMPLE(invariant, induct), EXAMPLE(arithmetic, bounds), EXAMPLE(mixed, guard),
    EXAMPLE(overflow, carries), EXAMPLE(x86, scale)
};
/* Untrusted fixture encoder. At most 1710 bytes for the bounded tables. */
static void put(uint8_t **p, uint64_t x, unsigned n) {
    for (unsigned i = 0; i < n; ++i) *(*p)++ = (uint8_t)(x >> (8*i));
}

static size_t encode(const K3Goal *g, uint8_t out[2048]) {
    uint8_t *p = out;
    *p++ = g->objects;
    *p++ = g->words;
    *p++ = g->atoms;
    *p++ = g->hyps;
    *p++ = g->split;
    *p++ = g->next;
    for (unsigned i = 0; i < g->objects; ++i) {
        *p++ = g->obj[i].op;
        *p++ = g->obj[i].symbol;
        *p++ = g->obj[i].arg;
    }
    for (unsigned i = 0; i < g->words; ++i) {
        *p++ = g->word[i].op;
        *p++ = g->word[i].a;
        *p++ = g->word[i].b;
        if (g->word[i].op == K3_CONST) put(&p, g->word[i].constant, 8);
    }
    for (unsigned i = 0; i < g->atoms; ++i) {
        *p++ = g->atom[i].op;
        *p++ = g->atom[i].a;
        *p++ = g->atom[i].b;
        if (g->atom[i].op == K3_GE) for (int j = 0; j <= 2*K3_DIM; ++j)
            put(&p, (uint32_t)g->atom[i].linear[j], 4);
    }
    unsigned width = (g->atoms + 7) / 8;
    for (unsigned i = 0; i <= g->hyps; ++i) {
        K3Clause c = i == g->hyps ? g->goal : g->hyp[i];
        put(&p, c.pos, width);
        put(&p, c.neg, width);
    }
    return (size_t)(p - out);
}
