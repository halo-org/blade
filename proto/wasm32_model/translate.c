/* Exact translation validation for the pure wrapping-u32 diamond fragment.
 * The source is a flat CFG with SSA indices and a join block argument. The
 * target is an independently decoded, stack-validated two-argument body.
 * Match terms structurally, not by hashing, testing inputs, or re-emission. */
#include "model.h"
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); exit(1); } } while (0)

typedef enum { PARAM, LIT, ADD, SUB, MUL, XOR, AND, OR, LT, EQ, PHI } Kind;
typedef struct { Kind op; unsigned a,b,c; } Term;
typedef enum { COND, JUMP, RETURN } Exit;
typedef struct { unsigned first, count; Exit exit; unsigned value, yes, no; } Block;
typedef struct { Term row[10]; Block block[4]; } Mir;

static bool commutes(Kind k) {
    return k == ADD || k == MUL || k == XOR || k == AND || k == OR || k == EQ;
}

typedef struct { Term row[OPS+16]; unsigned n; } Arena;
static unsigned intern(Arena *a, Kind op, unsigned x, unsigned y, unsigned z) {
    if (commutes(op) && x > y) { unsigned t = x; x = y; y = t; }
    for (unsigned j=1; j<=a->n; ++j) {
        Term e = a->row[j];
        if (e.op == op && e.a == x && e.b == y && e.c == z) return j;
    }
    a->row[++a->n] = (Term){op,x,y,z};
    return a->n;
}

/* Each successor receives only IDs dominating its entry. */
static unsigned source(Arena *a, const Mir *m) {
    unsigned id[10] = {0}, out[4], expected = 0;
    for (unsigned j=0; j<4; ++j) {
        Block b = m->block[j];
        if (b.first != expected || b.count > 10-expected) return 0;
        if (j==0 && (b.exit != COND || b.yes != 1 || b.no != 2)) return 0;
        if ((j==1 || j==2) && (b.exit != JUMP || b.yes != 3)) return 0;
        if (j==3 && b.exit != RETURN) return 0;
        for (unsigned k=0; k<b.count; ++k) {
            unsigned i = expected++;
            Term e = m->row[i];
            if (e.op == PARAM || e.op == LIT) {
                if (e.op == PARAM && e.a >= 2) return 0;
                id[i] = intern(a,e.op,e.a,0,0);
            } else if (e.op == PHI) {
                if (j!=3 || k!=0) return 0;
                id[i] = intern(a,PHI,out[0],out[1],out[2]);
            } else {
                if (e.a>=i || e.b>=i || !id[e.a] || !id[e.b]) return 0;
                id[i] = intern(a,e.op,id[e.a],id[e.b],0);
            }
        }
        if (b.value>=expected || !id[b.value]) return 0;
        out[j] = id[b.value];
        if (j) for (unsigned i=b.first; i<expected; ++i) id[i] = 0;
    }
    return expected == 10 ? out[3] : 0;
}

static unsigned target(Arena *a, const Function *f) {
    unsigned st[STACK], sp = 0, depth = 0;
    struct { unsigned test, yes; } branch[LABELS];
    for (unsigned pc=1; pc<f->n; ++pc) {
        const Instr *i = &f->code[pc];
        Kind op;
        switch (i->op) {
        case GET: st[sp++] = intern(a,PARAM,i->imm,0,0); continue;
        case CONST: st[sp++] = intern(a,LIT,(unsigned)i->k.lo,0,0); continue;
        case IF:
            if (i->result != I32) return 0;
            branch[depth++].test = st[--sp];
            continue;
        case ELSE:
            branch[depth-1].yes = st[--sp];
            continue;
        case END:
            if (!depth) return sp==1 ? st[0] : 0;
            --depth;
            st[sp-1] = intern(a,PHI,branch[depth].test,branch[depth].yes,st[sp-1]);
            continue;
        case 0x6a: op = ADD; break;
        case 0x6b: op = SUB; break;
        case 0x6c: op = MUL; break;
        case 0x71: op = AND; break;
        case 0x72: op = OR; break;
        case 0x73: op = XOR; break;
        case 0x49: op = LT; break;
        case 0x46: op = EQ; break;
        default: return 0;
        }
        --sp;
        st[sp-1] = intern(a,op,st[sp-1],st[sp],0);
    }
    return 0;
}

static bool proven(Module *m, const Mir *mir, const uint8_t *bytes, size_t n) {
    Arena a;
    a.n = 0;
    unsigned result = source(&a,mir);
    if (!result || !body(m,0,bytes,n)) return false;
    return target(&a,&m->fn[0]) == result;
}

static Mir example(unsigned seed) {
    unsigned k = seed % 63 + 1;
    seed /= 63;
    Kind left = ADD + seed % 6, right = ADD + seed / 6 % 6;
    Kind test = (seed/36)%2 ? EQ : LT;
    return (Mir){
        .row = {{PARAM,0,0,0},{PARAM,1,0,0},{LIT,k,0,0},{test,0,1,0},
                {left,0,2,0},{XOR,4,1,0},{right,1,2,0},{SUB,6,0,0},
                {PHI,0,0,0},{ADD,8,2,0}},
        .block = {{0,4,COND,3,1,2},{4,2,JUMP,5,3,0},
                  {6,2,JUMP,7,3,0},{8,2,RETURN,9,0,0}}
    };
}

/* Postfix stackifier. Reverse commutative operands so the checker must
 * reason about terms, not compare a single canonical instruction sequence. */
static void emit(const Mir *m, unsigned id, uint8_t *buf, unsigned *n) {
    static const unsigned opcode[] = {0,0,106,107,108,115,113,114,73,70};
    Term e = m->row[id];
    if (e.op == PARAM || e.op == LIT) {
        buf[(*n)++] = e.op == PARAM ? GET : CONST;
        buf[(*n)++] = e.a; /* generator restricts literal to 1..63 */
    } else if (e.op == PHI) {
        Block b = m->block[0];
        emit(m,b.value,buf,n);
        buf[(*n)++] = IF;
        buf[(*n)++] = I32;
        emit(m,m->block[b.yes].value,buf,n);
        buf[(*n)++] = ELSE;
        emit(m,m->block[b.no].value,buf,n);
        buf[(*n)++] = END;
    } else {
        emit(m,commutes(e.op) ? e.b : e.a,buf,n);
        emit(m,commutes(e.op) ? e.a : e.b,buf,n);
        buf[(*n)++] = opcode[e.op];
    }
}

int main(void) {
    static Module m;
    m.n = 1;
    m.fn[0].sig = (Type){2,{I32,I32},I32};
    const unsigned count = 63*6*6*2;
    for (unsigned j=0; j<count; ++j) {
        Mir ir = example(j);
        uint8_t bytes[128] = {0}; /* no additional locals */
        unsigned n = 1;
        emit(&ir,ir.block[3].value,bytes,&n);
        bytes[n++] = END;
        REQUIRE(proven(&m,&ir,bytes,n));
        Mir swapped = ir;
        swapped.block[1].value = 4; /* different value passed to the join */
        REQUIRE(!proven(&m,&swapped,bytes,n));
        bytes[n-2] = 0x6b; /* valid stack, different operation */
        REQUIRE(body(&m,0,bytes,n) && !proven(&m,&ir,bytes,n));
        bytes[n-2] = NOP; /* two results instead of one */
        REQUIRE(!body(&m,0,bytes,n));
        bytes[n-2] = 0x6a;
        ir.row[6].a = 5; /* not dominated by the other arm */
        REQUIRE(!proven(&m,&ir,bytes,n));
    }
    printf("trans_val_fns_proven=%u\n",count);
    return 0;
}
