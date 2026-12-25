#include "compiler.h"

/* T26 linear scan specialized to acyclic regions plus one natural loop.
   Intervals are numbered in layout order (not SSA ID order after GVN).
   Extend loop-live values through the backedge. The fixed region builders
   fit the available registers; reject pressure overflow, never miscompile. */
static bool linear(const Fn *f, CFG *cfg, int *reg) {
    int last[NV] = {0}, pos[NV] = {0}, hint[NV] = {0}, pc = 0;
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        int id = ID(f,b,j);
        Ins i = f->ins[id];
        pos[id] = ++pc;
        if (i.op != PHI) for (int k = 0; k < 3 && i.v[k]; ++k) last[i.v[k]] = pc;
    }
    EACH_BLOCK(f,b) {
        Ins t = term(f,b);
        if (t.op != JMP) continue;
        int d = succ(t,0), end = pos[ID(f,b,f->b[b].n-1)];
        EACH_INS(f,d,j) {
            int id = ID(f,d,j);
            Ins phi = f->ins[id];
            if (phi.op != PHI) break;
            int src = phi.v[cfg->pred[d][0] != b];
            if (last[src] < end) last[src] = end;
            if (d <= b) hint[src] = id;
        }
        if (d <= b) {
            int head = pos[ID(f,d,0)];
            for (int k = 1; k <= f->n; ++k)
                if (pos[k] < head && last[k] >= head && last[k] < end) last[k] = end;
        }
    }
    int owner[16] = {0};
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        int id = ID(f,b,j);
        Ins i = f->ins[id];
        if (i.op >= JMP) continue;
        unsigned free = 0xfC7u; /* AX,CX,DX,SI,DI,R8..11 */
        for (int k = 0; k < 16; ++k)
            if (owner[k] && last[owner[k]] >= pos[id]) free &= ~(1u<<k);
        int dst = -1;
        if (i.op == ARG) dst = (int[]){AX,CX,DX}[i.k];
        else if (i.op != PHI && i.v[0] && last[i.v[0]] == pos[id]) dst = reg[i.v[0]];
        else if (hint[id] && (free >> reg[hint[id]] & 1)) dst = reg[hint[id]];
        else if (free) dst = __builtin_ctz(free);
        if (dst < 0) return false;
        reg[id] = dst;
        owner[dst] = id;
    }
    return true;
}

static void lower(Code *g, Module *m) {
    Fn *f = &m->fn[0];
    CFG cfg;
    XCode *c = &g->x;
    int reg[NV] = {0};
    if (!inspect(f,&cfg,m->n) || !optimize(m,f,&cfg,&g->stats) || !linear(f,&cfg,reg)) {
        c->error = X_BAD;
        return;
    }
    XLabel *block[NB];
    EACH_BLOCK(f,b) block[b] = label(g);
    EACH_BLOCK(f,b) {
        bind(c,block[b]);
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins i = f->ins[id];
            int d = reg[id], a = reg[i.v[0]], r = reg[i.v[1]];
            switch (i.op) {
            case ARG: case PHI: break;
            case LIT: lit(c,d,i.k); break;
            case RET: mov(c,AX,a); break;
            case BLT:
                op(c,X_CMP,a,r);
                jump(c,X_AE,block[succ(i,1)]);
                if (succ(i,0) != b+1) jump(c,X_JMP,block[succ(i,0)]);
                break;
            case JMP: {
                int dest = succ(i,0), copies[8], n = 0;
                EACH_INS(f,dest,k) {
                    int v = ID(f,dest,k);
                    Ins phi = f->ins[v];
                    if (phi.op != PHI) break;
                    int in = reg[phi.v[cfg.pred[dest][0] != b]];
                    if (in != reg[v]) {
                        assert(n < 8);
                        x_stack(c,0,64,xr(in));
                        copies[n++] = reg[v];
                    }
                }
                while (n) x_stack(c,1,64,xr(copies[--n]));
                if (dest != b+1) jump(c,X_JMP,block[dest]);
                break;
            }
            case LOAD8: x_extend(c,0,32,d,8,xs(a,r,1,0)); break;
            case LOAD64: load(c,d,xs(a,r,8,0)); break;
            default:
                mov(c,d,a);
                if (i.op == MIN || i.op == MAX) {
                    op(c,X_CMP,d,r);
                    x_cmov(c,i.op == MIN ? X_A : X_B,64,d,xr(r));
                } else if (i.op == SHR || i.op == SHL)
                    x_shift(c,i.op == SHR ? X_SHR : X_SHL,64,xr(d),i.k);
                else if (i.op == MUL) x_imul(c,64,d,xr(r));
                else if (i.op == ADD || i.op == XOR) op(c,i.op == ADD ? X_ADD : X_XOR,d,r);
                else c->error = X_BAD;
            }
        }
    }
}

#define INS(f,b,op,a,c,k) append(f,b,(Ins){op,{a,c},k})
#define BIN(op,a,b) INS(f,0,op,a,b,0)

/* SplitMix finalizer. The loop carries the incremented seed separately. */
void mix(Code *g) {
    Module m = {.n=1};
    Fn *f = m.fn;
    int a = INS(f,0,ARG,0,0,0);
    const Word mult[] = {0xbf58476d1ce4e5b9ULL,0x94d049bb133111ebULL};
    const int shift[] = {30,27,31};
    for (int i = 0; i < 3; ++i) {
        int t = INS(f,0,SHR,a,0,shift[i]);
        a = BIN(XOR,a,t);
        if (i < 2) {
            t = INS(f,0,LIT,0,0,mult[i]);
            a = BIN(MUL,a,t);
        }
    }
    BIN(RET,a,0);
    lower(g,&m);
}

void pivot(Code *g) {
    Module m = {.n=1};
    Fn *f = m.fn;
    int a = INS(f,0,ARG,0,0,0), b = INS(f,0,ARG,0,0,1), c = INS(f,0,ARG,0,0,2);
    int lo = BIN(MIN,a,b), hi = BIN(MAX,a,b);
    int middle = BIN(MIN,hi,c);
    int result = BIN(MAX,lo,middle);
    BIN(RET,result,0);
    lower(g,&m);
}

void checksum(Code *g, bool bytes) {
    Module m = {.n=2};
    Fn *f = &m.fn[1];
    int h = INS(f,0,ARG,0,0,0), w = INS(f,0,ARG,0,0,1);
    int high = INS(f,0,LIT,0,0,1ULL<<40), low = INS(f,0,LIT,0,0,435);
    int prime = BIN(ADD,high,low), mix = BIN(XOR,h,w);
    int folded = BIN(MUL,mix,prime);
    BIN(RET,folded,0);
    f = m.fn;
    int base = INS(f,0,ARG,0,0,0), n = INS(f,0,ARG,0,0,1);
    int zero = BIN(LIT,0,0), init = BIN(LIT,0,0);
    INS(f,0,JMP,0,0,1);
    int i = INS(f,1,PHI,zero,0,0), hash = INS(f,1,PHI,init,0,0);
    append(f,1,branch(BLT,i,n,2,3));
    INS(f,2,BOUNDS,i,n,0);
    int word = INS(f,2,bytes ? LOAD8 : LOAD64,base,i,0);
    f->ins[hash].v[1] = append(f,2,(Ins){CALL,{hash,word,word},1});
    int one = INS(f,2,LIT,0,0,1);
    INS(f,2,CAN_INC,i,0,0);
    f->ins[i].v[1] = INS(f,2,ADD,i,one,0);
    INS(f,2,JMP,0,0,1);
    INS(f,3,RET,hash,0,0);
    lower(g,&m);
}
