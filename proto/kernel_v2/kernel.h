#ifndef BLADE_KERNEL_H
#define BLADE_KERNEL_H
#include <stdint.h>
#include <stddef.h>
#define NEED(c) do { if (!(c)) return 0; } while (0)
enum { MAX=32, STACK=64, DIM=3, CARRIES=3, INPUTS=4, NEG=128, FALSE=255 };
// For binary constructors, arg is the recursive (left) operand and symbol the right.
enum { OBJ=1, APP, NAT, LIST, ZERO, NIL, SUCC, CONS, PLUS, CAT, LEN };
typedef struct { uint8_t op, symbol, arg; } Object;
enum { VAR=1, CONST, NOT, XOR, AND, OR, ADD, SUB, DOUBLE };
typedef struct { uint8_t op, a, b; uint64_t constant; } Word;
enum { PROP=1, EQ, PRED, GE, WORD_EQ, FLAG_EQ };
typedef struct { uint8_t op, a, b; int32_t linear[2*DIM+1]; } Atom;
typedef struct { uint32_t pos, neg; } Clause;
typedef struct {
    uint8_t objects, words, atoms, hyps;
    Object obj[MAX]; Word word[MAX]; Atom atom[MAX];
    Clause hyp[MAX], goal;
    uint8_t split, next; // affine induction partitions hypotheses at split
    uint8_t formal, base, zero, successor; // structural: formal = variable ID + 1
} Goal;
typedef struct {
    Clause stack[STACK], saved[STACK]; uint8_t slot[MAX], sort[MAX], slots, width; uint32_t lane[MAX];
} Arena;
// Byte instructions: HYP/LOAD/RES id, RUP n k lit[k], FARKAS lit n weight[n],
// REFL..SUBST and DEF result, BLAST result mask, INST result formal actual.
enum { HYP=1, SAVE, LOAD, STEP, IH, RES, RUP, FARKAS, REFL, SYM, TRANS,
       CONG, SUBST, BLAST, DEF, INST };
size_t check_goal(const Goal *, const uint8_t *, size_t, Arena *);
// T20: signed 1-based literals and terms. Separate scratch for wide CDCL traces.
enum { BVARS=768, TERMS=48, HT=64, CLAUSES=2304, LITS=16384 };
enum { G_INPUT, G_AND, G_XOR, G_DIFF, G_EQ };
enum { CHAIN=1, CYCLE, EXPLAIN }; enum { MERGE=1, READ, SAME_FN };
typedef struct { int op,x,y,k; } Gate;
typedef struct { int f,x,y,guard; } Term;
typedef struct {
    int n,nt,nh; Gate gate[BVARS+1]; Term term[TERMS+1]; int hyp[HT];
} Circuit;
typedef struct {
    int16_t db[LITS], start[CLAUSES+1], clause[BVARS+1];
} Replay;
size_t refute(const Circuit *, const int *, size_t, Replay *);
#endif
