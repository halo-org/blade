#include "kernel.h"

#define POS(id) (UINT32_C(1) << (id))
#define VAR(id) { .op = VAR, .a = (id) }
#define WORD(kind, x, y) { .op = (kind), .a = (x), .b = (y) }
#define ATOM(kind, x, y) { .op = (kind), .a = (x), .b = (y) }
#define GE(...) { .op = GE, .linear = { __VA_ARGS__ } }
#define COUNT(xs) (sizeof(xs) / sizeof((xs)[0]))

/* P, P -> Q, Q -> R, Q -> S, R & S -> T |- T. Reuse Q. */
static const Goal resolution = {
    .atoms = 5, .hyps = 5,
    .atom = {{.op=PROP}, {.op=PROP}, {.op=PROP}, {.op=PROP}, {.op=PROP}},
    .hyp = {{1,0}, {2,1}, {4,2}, {8,2}, {16,12}}, .goal = {16,0}
};
static const uint8_t resolve[] = {
    HYP,0, HYP,1, RES,0, SAVE,
    LOAD,0, HYP,2, RES,1, LOAD,0, HYP,3, RES,1,
    HYP,4, RES,3, RES,2
};

/* Implication transitivity over a chain, as a single RUP addition. */
static const Goal implication = {
    .atoms = 4, .hyps = 3, .atom = {{.op=PROP}, {.op=PROP}, {.op=PROP}, {.op=PROP}},
    .hyp = {{2,1}, {4,2}, {8,4}}, .goal = {8,1}
};
static const uint8_t rup[] = {HYP,0, HYP,1, HYP,2, RUP,3,2,NEG,3};

/* b=a, b=c, P(h(f(a))) |- P(h(f(c))). */
static const Goal predicate = {
    .objects = 7, .atoms = 8, .hyps = 3,
    .obj = {{.op=OBJ}, {.op=OBJ}, {.op=OBJ}, {APP,7,0}, {APP,7,2},
            {APP,8,3}, {APP,8,4}},
    .atom = {ATOM(EQ,1,0), ATOM(EQ,0,1), ATOM(EQ,1,2),
             ATOM(EQ,0,2), ATOM(EQ,3,4), ATOM(EQ,5,6),
             ATOM(PRED,9,5), ATOM(PRED,9,6)},
    .hyp = {{1,0}, {4,0}, {64,0}}, .goal = {128,0}
};
static const uint8_t substitute[] = {
    HYP,0, SYM,1, HYP,1, TRANS,3, CONG,4, CONG,5,
    HYP,2, SUBST,7
};

/* Induct on the number of loop iterations. Initial i<=0 and left<=len;
   i'<=i+1, left'<=left-1, len'>=len preserve i+left<=len. */
static const Goal invariant = {
    .atoms = 7, .hyps = 5, .split = 2, .next = 6,
    .atom = {GE(0,-1), GE(0,0,-1,1), GE(0,-1,-1,1), GE(1,1,0,0,-1),
             GE(-1,0,1,0,0,-1), GE(0,0,0,-1,0,0,1), GE(0,0,0,0,-1,-1,1)},
    .hyp = {{1,0}, {2,0}, {8,0}, {16,0}, {32,0}}, .goal = {4,0}
};
static const uint8_t induct[] = {
    HYP,0, HYP,1, FARKAS,2,2,1,1, STEP,
    IH, HYP,2, HYP,3, HYP,4, FARKAS,6,4,1,1,1,1
};

/* x>=y, 2y>=z, 2x<z |- false, via weights 2:1:1. */
static const Goal arithmetic = {
    .atoms = 3, .hyps = 3,
    .atom = {GE(0,1,-1), GE(0,0,2,-1), GE(0,2,0,-1)},
    .hyp = {{1,0}, {2,0}, {0,4}}
};
static const uint8_t bounds[] = {
    HYP,0, HYP,1, HYP,2, FARKAS,FALSE,3,2,1,1
};

/* Derive a bound by resolving a guarded inequality and use the result
   to discharge a Boolean postcondition. */
static const Goal mixed = {
    .atoms = 4, .hyps = 3,
    .atom = {GE(0,1,-1), GE(0,0,1,-1), GE(0,1,0,-1), {.op=PROP}},
    .hyp = {{1,0}, {2,1}, {8,4}}, .goal = {8,0}
};
static const uint8_t guard[] = {
    HYP,0, SAVE, LOAD,0, LOAD,0, HYP,1, RES,0,
    FARKAS,2,2,1,1, HYP,2, RES,2
};

/* Overflow iff (x+y) <u x iff (UINT64_MAX-x) <u y. Unsigned less-than
   is subtraction's final borrow. All three carries agree at every cut. */
static const Goal overflow = {
    .words = 6, .atoms = 2,
    .word = {VAR(0), VAR(1), WORD(ADD,0,1), WORD(SUB,2,0),
             WORD(NOT,0,0), WORD(SUB,4,1)},
    .atom = {ATOM(FLAG_EQ,3,5), ATOM(FLAG_EQ,2,3)}, .goal = {1,0}
};
static const uint8_t carries[] = {BLAST,0,0x81};

/* lea.S: SIB (no base, RDI*2, disp32=0) and (RDI, RDI*1). */
static const Goal x86 = {
    .words = 3, .atoms = 1,
    .word = {VAR(0), WORD(DOUBLE,0,0), WORD(ADD,0,0)},
    .atom = {ATOM(WORD_EQ,1,2)}, .goal = {1,0}
};
static const uint8_t scale[] = {BLAST,0,0x09};

static const Goal reflexive = {
    .objects = 1, .atoms = 1, .obj = {{.op=OBJ}},
    .atom = {ATOM(EQ,0,0)}, .goal = {1,0}
};
static const uint8_t refl[] = {REFL,0};

typedef struct {
    const char *name;
    const Goal *goal;
    const uint8_t *proof;
    size_t size;
} Fixture;
#define EXAMPLE(g, proof) { #g, &(g), proof, sizeof(proof) }
// Prop S and forall x. P(x), P(x) -> Q(x) |- Q(x), with x arbitrary.
static const Goal prop = {
    .atoms=3, .hyps=3, .atom={{.op=PROP},{.op=PROP},{.op=PROP}},
    .hyp={{1,0},{2,1},{4,3}}, .goal={4,0}
};
static const uint8_t prop_proof[]={HYP,0,HYP,1,HYP,2,RUP,3,1,2};
static const Goal pred = {
    .objects=1, .obj={{.op=OBJ}}, .atoms=2, .hyps=2,
    .atom={ATOM(PRED,1,0),ATOM(PRED,2,0)}, .hyp={{1,0},{2,1}}, .goal={2,0}
};
static const uint8_t pred_proof[]={HYP,0,HYP,1,RES,0};
static const Goal symmetry = {
    .objects=2, .obj={{.op=OBJ},{.op=OBJ}}, .atoms=2, .hyps=1,
    .atom={ATOM(EQ,0,1),ATOM(EQ,1,0)}, .hyp={{1,0}}, .goal={2,0}
};
static const uint8_t symmetric[]={HYP,0,SYM,1};
static const Goal carry = {
    .words=3, .atoms=1, .word={VAR(0),WORD(DOUBLE,0,0),WORD(ADD,0,0)},
    .atom={ATOM(FLAG_EQ,1,2)}, .goal={1,0}
};
// (x+y)+z = x+(y+z) by induction on x. Specialize 0+y=y at y+z.
#define FN(op,x,y) {op,y,x}
#define E(x,y) ATOM(EQ,x,y)
static const Goal assoc = {
    .objects=19,.atoms=15,.goal={1,0},.formal=1,.base=1,.next=2,.zero=3,.successor=4,
    .obj={{.op=NAT},{.op=NAT},{.op=NAT},{.op=ZERO},FN(SUCC,0,0),
          FN(PLUS,0,1),FN(PLUS,1,2),FN(PLUS,5,2),FN(PLUS,0,6),FN(PLUS,3,1),
          FN(PLUS,9,2),FN(PLUS,3,6),FN(PLUS,4,1),FN(PLUS,12,2),FN(PLUS,4,6),
          FN(SUCC,5,0),FN(PLUS,15,2),FN(SUCC,7,0),FN(SUCC,8,0)},
    .atom={E(7,8),E(10,11),E(13,14),E(9,1),E(10,6),E(11,6),E(6,11),
           E(12,15),E(13,16),E(16,17),E(13,17),E(17,18),E(13,18),E(14,18),E(18,14)}
};
static const uint8_t associativity[]={
    DEF,3,SAVE,LOAD,0,CONG,4,LOAD,0,INST,5,1,6,SYM,6,TRANS,1,STEP,
    DEF,7,CONG,8,DEF,9,TRANS,10,IH,CONG,11,TRANS,12,DEF,13,SYM,14,TRANS,2
};
// length(xs ++ ys) = length(xs) + length(ys), arbitrary fresh head 13.
static const Goal append = {
    .objects=26,.atoms=21,.goal={1,0},.formal=1,.base=1,.next=2,.zero=2,.successor=14,
    .obj={{.op=LIST},{.op=LIST},{.op=NIL},{.op=ZERO},FN(CAT,0,1),
          FN(LEN,4,0),FN(LEN,0,0),FN(LEN,1,0),FN(PLUS,6,7),FN(CAT,2,1),
          FN(LEN,9,0),FN(LEN,2,0),FN(PLUS,11,7),{.op=OBJ},FN(CONS,0,13),
          FN(CAT,14,1),FN(LEN,15,0),FN(LEN,14,0),FN(PLUS,17,7),FN(CONS,4,13),
          FN(LEN,19,0),FN(SUCC,5,0),FN(SUCC,6,0),FN(PLUS,22,7),FN(SUCC,8,0),FN(PLUS,3,7)},
    .atom={E(5,8),E(10,12),E(16,18),E(9,1),E(10,7),E(11,3),E(12,25),E(25,7),
           E(12,7),E(7,12),E(15,19),E(16,20),E(20,21),E(16,21),E(21,24),
           E(16,24),E(17,22),E(18,23),E(23,24),E(18,24),E(24,18)}
};
static const uint8_t length_append[]={
    DEF,3,CONG,4,DEF,5,CONG,6,DEF,7,TRANS,8,SYM,9,TRANS,1,STEP,
    DEF,10,CONG,11,DEF,12,TRANS,13,IH,CONG,14,TRANS,15,
    DEF,16,CONG,17,DEF,18,TRANS,19,SYM,20,TRANS,2
};
static const Fixture examples[] = {
    EXAMPLE(resolution, resolve), EXAMPLE(implication, rup),
    EXAMPLE(predicate, substitute), EXAMPLE(reflexive, refl),
    EXAMPLE(invariant, induct), EXAMPLE(arithmetic, bounds), EXAMPLE(mixed, guard),
    EXAMPLE(overflow, carries), EXAMPLE(x86, scale), EXAMPLE(carry,scale),
    EXAMPLE(prop,prop_proof), EXAMPLE(pred,pred_proof), EXAMPLE(symmetry,symmetric),
    EXAMPLE(assoc,associativity), EXAMPLE(append,length_append)
};
