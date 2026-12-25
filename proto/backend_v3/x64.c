#define _GNU_SOURCE
#include "internal.h"
#include <sys/mman.h>

/* Locations: physical register, stack word (>=16), rematerialized LIT (-id).
 * RAX, R10 and R11 are reserved for instruction selection and shuffles. */
enum { AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15, SLOT };
static const int args[] = { DI, SI, DX };
enum { SAVED = (1<<BX)|(1<<BP)|(15<<R12),
       POOL = SAVED|(1<<DI)|(1<<SI)|(1<<DX)|(1<<CX)|(1<<R8)|(1<<R9) };

typedef struct {
    int loc[NV], slots, frame;
    unsigned saved;
    bool calls, tail[NV];
} Plan;

typedef struct { Word w[(NV+63)/64]; } Bits;
#define EACH_BIT(set,x) \
    for (int word = 0; word < (NV+63)/64; ++word) \
        for (Word mask = (set).w[word]; mask; mask &= mask-1) \
            for (int x = word*64 + __builtin_ctzll(mask); x >= 0; x = -1)
static void insert(Bits *s, int x) { s->w[x/64] |= (Word)1 << (x%64); }
static void remove_bit(Bits *s, int x) { s->w[x/64] &= ~((Word)1 << (x%64)); }

static Bits outgoing(const Fn *f, const CFG *g, int b, Bits *in) {
    Bits live = {0};
    Ins t = term(f,b);
    for (int e = 0; e < edges(t); ++e) {
        int d = succ(t,e);
        for (int k = 0; k < (NV+63)/64; ++k) live.w[k] |= in[d].w[k];
        EACH_INS(f,d,j) {
            Ins i = f->ins[ID(f,d,j)];
            if (i.op != PHI) break;
            insert(&live,i.v[g->pred[d][0] != b]);
        }
    }
    return live;
}

// Reverse postorder places each definition before its non-phi uses even if
// block numbers are not topological. Edge-local phi uses come from outgoing.
static void visit(const Fn *f, int b, int *order, int *n, unsigned *seen) {
    if (*seen & (1u << b)) return;
    *seen |= 1u << b;
    Ins t = term(f,b);
    for (int i = edges(t)-1; i >= 0; --i) visit(f,succ(t,i),order,n,seen);
    order[--*n] = b;
}

// T26's block-split weighted linear scan with one stable home per SSA id.
// Reconstruct owners from live-ins, so a disjoint sibling can reuse the
// same registers. Reads precede writes to permit coalescing with dying uses.
static void linear(const Fn *f, const CFG *g, Plan *p, Stats *s) {
    int blocks[NB], n = f->nb, end[NV], weight[NV] = {0}, hint[NV] = {0};
    unsigned seen = 0;
    visit(f,0,blocks,&n,&seen);
    Bits in[NB] = {0}, across = {0};
    bool changed;
    do {
        changed = false;
        for (int i = f->nb-1; i >= 0; --i) {
            int b = blocks[i];
            Bits live = outgoing(f,g,b,in);
            for (int j = f->b[b].n-1; j >= 0; --j) {
                int id = ID(f,b,j);
                Ins x = f->ins[id];
                remove_bit(&live,id);
                if (x.op == CALL && !p->tail[id]) {
                    p->calls = true;
                    for (int k = 0; k < (NV+63)/64; ++k) across.w[k] |= live.w[k];
                }
                if (x.op != PHI)
                    for (int k = 0; k < 3 && x.v[k]; ++k) insert(&live,x.v[k]);
            }
            if (memcmp(&in[b],&live,sizeof live)) { in[b] = live; changed = true; }
        }
    } while (changed);
    // Weight uses before assigning a single home. Each natural backedge
    // contributes one nesting level to blocks on paths back to its header.
    unsigned depth[NB] = {0};
    EACH_BLOCK(f,latch) {
        Ins t = term(f,latch);
        for (int k = 0; k < edges(t); ++k) {
            int head = succ(t,k);
            if (!dominates(g,head,latch)) continue;
            unsigned loop = 1u << head, work = 1u << latch;
            while (work & ~loop) {
                int b = __builtin_ctz(work & ~loop);
                loop |= 1u << b;
                for (int j=0; j<g->count[b]; ++j) work |= 1u << g->pred[b][j];
            }
            EACH_BLOCK(f,b) if ((loop >> b) & 1) ++depth[b];
        }
    }
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        Ins x = f->ins[ID(f,b,j)];
        for (int k = 0; k < 3 && x.v[k]; ++k)
            weight[x.v[k]] += 1 << (depth[b] < 4 ? depth[b]*2 : 8);
    }
    for (int i = 0; i < f->nb; ++i) {
        int b = blocks[i], owner[SLOT] = {0};
        EACH_BIT(in[b],v) {
            int r = p->loc[v];
            if (r > 0 && r < SLOT) { assert(!owner[r]); owner[r] = v; }
        }
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins x = f->ins[id];
            end[id] = 2*j+1;
            for (int k = 0; k < 3 && x.v[k]; ++k) {
                int v = x.v[k];
                if (x.op != PHI) end[v] = 2*j;
                else hint[v] = id;
            }
            if (x.op == LIT) p->loc[id] = -id;
        }
        Bits out = outgoing(f,g,b,in);
        EACH_BIT(out,v) end[v] = 2*f->b[b].n;
        // Propagate a backedge hint down a chain of dying operands so the
        // accumulator is already in its incoming home at the loop latch.
        for (int j = f->b[b].n-1; j >= 0; --j) {
            int id = ID(f,b,j);
            Ins x = f->ins[id];
            if (!hint[id] || x.op < ADD || x.op > ROR32) continue;
            for (int k = 0; k < (commutes(x.op) ? 2 : 1); ++k) {
                int v = x.v[k];
                if (end[v] == 2*j && !hint[v]) hint[v] = hint[id];
            }
        }
        EACH_INS(f,b,j) {
            int v = ID(f,b,j), start = 2*j+1;
            Ins x = f->ins[v];
            if (x.op == LIT || p->tail[v] || (x.op > LOAD64 && x.op != CALL)) continue;
            unsigned mask = across.w[v/64] >> (v%64) & 1 ? SAVED : POOL;
            unsigned free = mask;
            int victim = -1, sparse = v;
            for (unsigned rs = mask; rs; rs &= rs-1) {
                int r = __builtin_ctz(rs), u = owner[r];
                if (!u || end[u] < start) continue;
                free &= ~(1u << r);
                if ((end[u]-start)*(1+weight[sparse]) > (end[sparse]-start)*(1+weight[u])) {
                    victim = r;
                    sparse = u;
                }
            }
            int want = x.op == ARG ? args[x.k] : p->loc[hint[v]];
            if (!(want > 0 && want < SLOT && (free >> want & 1))) {
                want = 0;
                if (x.op == PHI || (x.op >= COPY && x.op <= ROR32)) {
                    for (int k = 0; k < (x.op == PHI || commutes(x.op) ? 2 : 1); ++k) {
                        int loc = p->loc[x.v[k]];
                        if (loc > 0 && loc < SLOT && (free >> loc & 1)) { want = loc; break; }
                    }
                }
            }
            if (!free) {
                p->loc[sparse] = SLOT + p->slots++;
                ++s->spills;
                if (victim < 0) continue;
                free = 1u << victim;
            }
            if (want) { free = 1u << want; ++s->coalesced; }
            if (free & ~SAVED) free &= ~SAVED;
            int r = __builtin_ctz(free);
            owner[r] = v;
            p->loc[v] = r;
            p->saved |= (1u << r) & SAVED;
        }
    }
}

typedef struct { int pos, label; } Fix;
typedef struct {
    uint8_t *code;
    int pc, nfix, base, labels[NF*NB];
    Fix fixes[2*NF*NV];
    const Fn *f;
    const CFG *g;
    Plan p;
    Stage stage;
    Stats *stats;
} Buf;

/* Space for two maximal edge shuffles and the instruction stream per
 * function. All branch displacements are relative to the following PC. */
enum { CAP = 128 * NV * NF };
static void byte(Buf *a, int v) { assert(a->pc < CAP); a->code[a->pc++] = v; }
static void dword(Buf *a, uint32_t v) {
    assert(a->pc + 4 <= CAP);
    memcpy(a->code + a->pc,&v,4);
    a->pc += 4;
}
static void patch(Buf *a, int pos, int dest) {
    int32_t d = dest - (pos + 4);
    memcpy(a->code + pos,&d,4);
}
static void target(Buf *a, int label) {
    a->fixes[a->nfix++] = (Fix){a->pc,label};
    dword(a,0);
}
static void rex(Buf *a, bool w, int r, int x, int b) {
    int v = 0x40 | (w<<3) | ((r>>3)<<2) | ((x>>3)<<1) | (b>>3);
    if (v != 0x40) byte(a,v);
}
static int modrm(int mod, int r, int b) { return mod<<6 | (r&7)<<3 | (b&7); }
static void rr(Buf *a, bool wide, int op, int r, int b) {
    rex(a,wide,r,0,b);
    byte(a,op);
    byte(a,modrm(3,r,b));
}
static bool fits8(Word k) { return (Word)(int8_t)k == k; }
static bool fits32(Word k) { return (Word)(int32_t)k == k; }
static void imm(Buf *a, bool wide, int ext, int r, Word k) {
    assert(fits32(k));
    rr(a,wide,fits8(k) ? 0x83 : 0x81,ext,r);
    if (fits8(k)) byte(a,k); else dword(a,k);
}
static void stack(Buf *a, int op, int r, int slot) {
    int offset = 8*(slot-SLOT);
    rex(a,true,r,0,SP);
    byte(a,op);
    byte(a,modrm(fits8(offset) ? 1 : 2,r,SP));
    byte(a,0x24);
    if (fits8(offset)) byte(a,offset); else dword(a,offset);
}
static bool reg(int x) { return x >= 0 && x < SLOT; }
static Word literal(Buf *a, int x) { return a->f->ins[-x].k; }
static void move(Buf *a, int d, int x) {
    if (d == x) return;
    if (!reg(d)) {
        if (!reg(x)) { move(a,R11,x); x = R11; }
        stack(a,0x89,x,d);
    } else if (x < 0) {
        Word v = literal(a,x);
        bool wide = v > UINT32_MAX;
        rex(a,wide,0,0,d);
        byte(a,0xb8+(d&7));
        dword(a,v);
        if (wide) dword(a,v>>32);
    } else if (reg(x)) rr(a,true,0x89,x,d);
    else stack(a,0x8b,d,x);
}
static int materialize(Buf *a, int x, int tmp) {
    if (reg(x)) return x;
    move(a,tmp,x);
    return tmp;
}

typedef struct { int d, x; } Move;
static void shuffle(Buf *a, Move *m, int n) {
    /* Schedule sink first. Break permutation cycles with R10; R11 stays
     * free for stack-to-stack copies even while a cycle is open. */
    while (n) {
        int i = 0;
        for (; i < n; ++i) {
            int k = 0;
            while (k < n && m[k].x != m[i].d) ++k;
            if (k == n || m[i].d == m[i].x) break;
        }
        if (i < n) {
            move(a,m[i].d,m[i].x);
            m[i] = m[--n];
        } else {
            int save = m[0].d;
            move(a,R10,save);
            for (int k = 0; k < n; ++k) if (m[k].x == save) m[k].x = R10;
        }
    }
}

static void lea(Buf *a, int dst, int base, int idx, int scale) {
    int r = reg(dst) ? dst : AX;
    bool disp = (base&7) == BP;
    rex(a,true,r,idx,base);
    byte(a,0x8d);
    byte(a,modrm(disp,r,SP));
    byte(a,modrm(scale,idx,base));
    if (disp) byte(a,0);
    move(a,dst,r);
    ++a->stats->leas;
}

// An adjacent single-use shift can disappear into its consumer's SIB.
static bool scaled(Buf *a, int b, int j, int id, int x) {
    const Fn *f = a->f;
    if (f->ins[id].k > 3 || !reg(x)) return false;
    int next = ID(f,b,j+1);
    Ins add = f->ins[next];
    if (add.op != ADD || (add.v[0] != id && add.v[1] != id)) return false;
    int base = a->p.loc[add.v[add.v[0] == id]];
    if (!reg(base)) return false;
    int uses = 0;
    EACH_BLOCK(f,blk) EACH_INS(f,blk,k) {
        Ins user = f->ins[ID(f,blk,k)];
        for (int u = 0; u < 3; ++u) uses += user.v[u] == id;
    }
    if (uses != 1) return false;
    lea(a,a->p.loc[next],base,x,f->ins[id].k);
    return true;
}

static void word_constant(Buf *a, int r, Word k) {
    rex(a,true,0,0,r);
    byte(a,0xb8+(r&7)); dword(a,k); dword(a,k >> 32);
}

/* m = floor(2^64/k). The high half of x*m is floor(x/k) or one
 * less. The remainder is >= k exactly in the latter case. Preserve DX,
 * which may contain another live value across the implicit MUL/DIV. */
static void divide(Buf *a, int d, int x, Word k) {
    move(a,AX,x);
    if (a->stage >= SELECT_LEA && !(k & (k-1))) {
        rr(a,true,0xc1,5,AX); byte(a,__builtin_ctzll(k));
    } else {
        move(a,R11,DX);
        if (a->stage < SELECT_LEA) {
            word_constant(a,R10,k);
            rr(a,false,0x31,DX,DX);
            rr(a,true,0xf7,6,R10);
        } else {
            ++a->stats->magic;
            move(a,R10,AX);
            word_constant(a,AX,UINT64_MAX/k); // non-power-of-two
            rr(a,true,0xf7,4,R10);
            word_constant(a,AX,k);
            rex(a,true,AX,0,DX); byte(a,0x0f); byte(a,0xaf); byte(a,modrm(3,AX,DX));
            rr(a,true,0x29,AX,R10);
            word_constant(a,AX,k);
            rr(a,true,0x39,AX,R10);
            move(a,AX,DX);
            imm(a,true,3,AX,UINT64_MAX); // sbb rax,-1
        }
        move(a,DX,R11);
    }
    move(a,d,AX);
}

static void arith(Buf *a, Ins i, int d, int x, int y) {
    int r = reg(d) ? d : AX;
    if (commutes(i.op) && (r == y || (x < 0 && y >= 0 && r != x))) {
        int tmp = x; x = y; y = tmp;
    }
    if (a->stage >= SELECT_LEA && reg(x)) {
        if (i.op == MUL && y < 0) {
            Word k = literal(a,y);
            if (k == 3 || k == 5 || k == 9) {
                lea(a,d,x,x,__builtin_ctzll(k-1));
                return;
            }
        }
        if (i.op == ADD && reg(y) && r != x && r != y) {
            lea(a,d,x,y,0);
            return;
        }
    }
    if (i.op == SUB && r == y && r != x) r = AX;
    if (i.op == ADD && r != x && reg(x) && y < 0 && fits8(literal(a,y))) {
        /* LEA folds a copy and a small add into one instruction. */
        rex(a,true,r,0,x);
        byte(a,0x8d);
        byte(a,modrm(1,r,x));
        if ((x&7) == SP) byte(a,0x24);
        byte(a,literal(a,y));
        ++a->stats->immediates;
    } else {
        move(a,r,x);
        if (i.op == SHL || i.op == ROR32 || i.op == SHL32 || i.op == SHR32) {
            int kind = i.op == ROR32 ? 1 : i.op == SHR32 ? 5 : 4;
            rr(a,i.op == SHL,0xc1,kind,r);
            byte(a,i.k);
            a->stats->rotates += i.op == ROR32;
        } else if (i.op == MUL) {
            int src = materialize(a,y,R10);
            rex(a,true,r,0,src);
            byte(a,0x0f); byte(a,0xaf);
            byte(a,modrm(3,r,src));
        } else {
            int ext = i.op == SUB ? 5 : i.op == XOR ? 6 : i.op == OR ? 1 : 0;
            if (y < 0 && fits32(literal(a,y))) {
                imm(a,i.op != ADD32,ext,r,literal(a,y));
                ++a->stats->immediates;
            } else rr(a,i.op != ADD32,1 + 8*ext,materialize(a,y,R10),r);
        }
    }
    move(a,d,r);
}

static void memory(Buf *a, Op op, int d, int x, int y, int z) {
    int base = materialize(a,x,AX), idx = materialize(a,y,R10);
    int r = op == STORE64 ? materialize(a,z,R11) : reg(d) ? d : R11;
    int scale = op == LOAD8 ? 0 : op == LOAD32 ? 2 : 3;
    rex(a,scale == 3,r,idx,base);
    if (op == LOAD8) { byte(a,0x0f); byte(a,0xb6); }
    else byte(a,op == STORE64 ? 0x89 : 0x8b);
    bool disp = (base&7) == BP;
    byte(a,modrm(disp,r,SP));
    byte(a,modrm(scale,idx,base));
    if (disp) byte(a,0);
    if (op != STORE64) move(a,d,r);
}

static void compare(Buf *a, int x, int y) {
    int r = materialize(a,x,AX);
    if (y < 0 && fits32(literal(a,y))) imm(a,true,7,r,literal(a,y));
    else rr(a,true,0x39,materialize(a,y,R10),r);
}
static void jump(Buf *a, int b) { byte(a,0xe9); target(a,a->base+b); }
static void edge(Buf *a, int b, int dst, bool fallthrough) {
    Move m[NV];
    int n = 0, pred = a->g->pred[dst][0] != b;
    EACH_INS(a->f,dst,j) {
        int id = ID(a->f,dst,j);
        Ins i = a->f->ins[id];
        if (i.op != PHI) break;
        m[n++] = (Move){a->p.loc[id],a->p.loc[i.v[pred]]};
    }
    shuffle(a,m,n);
    if (!fallthrough) jump(a,dst);
}
static bool needs_moves(Buf *a, int b, int dst) {
    int pred = a->g->pred[dst][0] != b;
    EACH_INS(a->f,dst,j) {
        int id = ID(a->f,dst,j);
        Ins i = a->f->ins[id];
        if (i.op != PHI) break;
        if (a->p.loc[id] != a->p.loc[i.v[pred]]) return true;
    }
    return false;
}

/* Rotate a PHI/compare-only loop header onto the backedge: replace the
 * unconditional jump and header test by a single conditional branch. */
static bool rotate(Buf *a, int b, int head) {
    if (head >= b) return false;
    Ins t = term(a->f,head);
    if ((t.op != BLT && t.op != BEQ) || succ(t,1) != b+1 ||
        needs_moves(a,head,succ(t,0)) || needs_moves(a,head,b+1)) return false;
    for (int j = 0; j+1 < a->f->b[head].n; ++j)
        if (a->f->ins[ID(a->f,head,j)].op != PHI) return false;
    edge(a,b,head,true);
    compare(a,a->p.loc[t.v[0]],a->p.loc[t.v[1]]);
    byte(a,0x0f); byte(a,t.op == BLT ? 0x82 : 0x84);
    target(a,a->base+succ(t,0));
    return true;
}

static void conditional(Buf *a, int b, Ins i, int x, int y) {
    compare(a,x,y);
    int take = succ(i,0), other = succ(i,1), cond = i.op == BLT ? 2 : 4;
    if (take == b+1) { int t = take; take = other; other = t; cond ^= 1; }
    if (needs_moves(a,b,take)) {
        /* Split a critical edge locally so only its copies execute. */
        byte(a,0x0f); byte(a,0x80+(cond^1));
        int pos = a->pc;
        dword(a,0);
        edge(a,b,take,false);
        patch(a,pos,a->pc);
    } else {
        byte(a,0x0f); byte(a,0x80+cond);
        target(a,a->base+take);
    }
    edge(a,b,other,other == b+1);
}

static void prologue(Buf *a) {
    Plan *p = &a->p;
    for (int r = 0; r < SLOT; ++r) if (p->saved >> r & 1) {
        rex(a,false,0,0,r); byte(a,0x50+(r&7));
    }
    p->frame = p->slots*8;
    if (p->calls && !((p->slots + __builtin_popcount(p->saved)) & 1)) p->frame += 8;
    if (p->frame) imm(a,true,5,SP,p->frame);
    Move m[NV];
    int n = 0;
    EACH_INS(a->f,0,j) {
        int id = ID(a->f,0,j);
        Ins i = a->f->ins[id];
        if (i.op != ARG) break;
        m[n++] = (Move){p->loc[id],args[i.k]};
    }
    shuffle(a,m,n);
}
static void epilogue(Buf *a, int x) {
    move(a,AX,x);
    if (a->p.frame) imm(a,true,0,SP,a->p.frame);
    for (int r = SLOT-1; r >= 0; --r) if (a->p.saved >> r & 1) {
        rex(a,false,0,0,r); byte(a,0x58+(r&7));
    }
    byte(a,0xc3);
}

// A jump to a shared constant-return block is also tail position when every
// return of the current function returns that same constant (e.g. quicksort).
static void tails(const Fn *f, int self, Plan *p) {
    bool uniform = true;
    Word result = 0;
    int exits = 0;
    EACH_BLOCK(f,b) {
        Ins t = term(f,b);
        if (t.op != RET) continue;
        Ins value = f->ins[t.v[0]];
        if (value.op != LIT || (exits && value.k != result)) uniform = false;
        result = value.k;
        ++exits;
    }
    EACH_BLOCK(f,b) if (f->b[b].n >= 2) {
        int id = ID(f,b,f->b[b].n-2);
        Ins call = f->ins[id], t = term(f,b);
        if (call.op != CALL || call.k != (Word)self) continue;
        if (t.op == RET && (t.v[0] == id || uniform)) p->tail[id] = true;
        if (t.op == JMP && uniform) {
            int dst = succ(t,0);
            if (f->b[dst].n == 1 && term(f,dst).op == RET) p->tail[id] = true;
        }
    }
}

// Jump into the existing activation after the ABI prologue. A parallel copy
// handles permuted arguments, including cycles and spilled parameter homes.
static void restart(Buf *a, Ins call, int entry) {
    Move m[NV];
    int n = 0;
    EACH_INS(a->f,0,j) {
        int id = ID(a->f,0,j);
        Ins arg = a->f->ins[id];
        if (arg.op != ARG) break;
        m[n++] = (Move){a->p.loc[id], a->p.loc[call.v[arg.k]]};
    }
    shuffle(a,m,n);
    byte(a,0xe9);
    dword(a,entry-(a->pc+4));
    ++a->stats->tail_jumps;
}

// Recognize a branch/empty arms/single phi diamond. No effects or trapping
// instructions may be speculated. Both arms and the join have no side entry.
static bool select_diamond(Buf *a, int b, Ins t, int x, int y) {
    const Fn *f = a->f;
    int yes = succ(t,0), no = succ(t,1), join = b+3;
    if (join >= f->nb || !((yes == b+1 && no == b+2) || (yes == b+2 && no == b+1)))
        return false;
    for (int arm = b+1; arm < join; ++arm)
        if (a->g->count[arm] != 1 || f->b[arm].n != 1 || term(f,arm).op != JMP ||
            succ(term(f,arm),0) != join) return false;
    int id = ID(f,join,0);
    Ins phi = f->ins[id];
    if (phi.op != PHI || f->ins[ID(f,join,1)].op == PHI) return false;
    int d = a->p.loc[id], r = reg(d) ? d : AX;
    int yesloc = a->p.loc[phi.v[yes > no]], noloc = a->p.loc[phi.v[yes < no]];
    int cc = t.op == BLT ? 2 : 4;
    if (r == yesloc) {
        int tmp = yesloc; yesloc = noloc; noloc = tmp;
        cc ^= 1;
    }
    compare(a,x,y);
    move(a,r,noloc);
    int src = materialize(a,yesloc,R10);
    rex(a,true,r,0,src);
    byte(a,0x0f); byte(a,0x40+cc); byte(a,modrm(3,r,src));
    move(a,d,r);
    ++a->stats->cmovs;
    return true;
}

static void emit(Buf *a, const Fn *f, const CFG *g, Tier tier, int index) {
    a->f = f; a->g = g; a->base = index*NB;
    memset(&a->p,0,sizeof a->p);
    Plan *p = &a->p;
    if (g->calls && a->stage >= TAIL) tails(f,index,p);
    if (tier == RELEASE) linear(f,g,p,a->stats);
    else {
        /* Dev: location is a direct function of the SSA id, no liveness
         * or selection pass. Even loop backedges can be emitted on sight. */
        p->calls = true;
        p->slots = FIELDS + f->n;
        for (int id = 1; id <= f->n; ++id)
            p->loc[id] = f->ins[id].op == LIT ? -id : SLOT + FIELDS + id-1;
    }
    int entry = 0;
    EACH_BLOCK(f,b) {
        a->labels[a->base+b] = a->pc;
        if (!b) { prologue(a); entry = a->pc; }
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins i = f->ins[id];
            int d = p->loc[id], x = p->loc[i.v[0]], y = p->loc[i.v[1]], z = p->loc[i.v[2]];
            switch (i.op) {
            case ARG: case PHI: break;
            case LIT: move(a,d,-id); break;
            case COPY: move(a,d,x); break;
            case UDIV: divide(a,d,x,i.k); break;
            case ULT:
                compare(a,x,y);
                byte(a,0x0f); byte(a,0x92); byte(a,0xc0); // setb al
                byte(a,0x0f); byte(a,0xb6); byte(a,0xc0); // movzx eax,al
                move(a,d,AX);
                break;
            case OR: case SHL32: case SHR32:
            case ADD: case SUB: case MUL: case XOR: case SHL: case ADD32: case ROR32:
                if (i.op == SHL && a->stage >= SELECT_LEA && scaled(a,b,j,id,x)) ++j;
                else arith(a,i,d,x,y);
                break;
            case LOAD8: case LOAD32: case LOAD64: case STORE64:
                memory(a,i.op,d,x,y,z); break;
            case GET: move(a,d,SLOT+i.k); break;
            case PUT: move(a,SLOT+i.k,x); break;
            case BOUNDS: case CAN_INC:
                if (i.op == BOUNDS) compare(a,x,y);
                else imm(a,true,7,materialize(a,x,AX),UINT64_MAX);
                byte(a,i.op == BOUNDS ? 0x72 : 0x75); byte(a,2);
                byte(a,0x0f); byte(a,0x0b); /* ud2 */
                break;
            case CALL: {
                if (p->tail[id]) {
                    restart(a,i,entry);
                    goto block_done;
                }
                Move m[] = {{DI,x},{SI,y},{DX,z}};
                shuffle(a,m,3);
                byte(a,0xe8); target(a,i.k*NB);
                move(a,d,AX);
                break;
            }
            case JMP:
                if (tier != RELEASE || !rotate(a,b,succ(i,0)))
                    edge(a,b,succ(i,0),succ(i,0) == b+1);
                break;
            case BLT: case BEQ:
                if (a->stage >= SELECT_LEA && select_diamond(a,b,i,x,y)) {
                    b += 2;
                    goto block_done;
                }
                conditional(a,b,i,x,y);
                break;
            case RET: epilogue(a,x); break;
            }
        }
    block_done:;
    }
}

int compile_stage(const Module *m, Tier tier, Stage stage, Image *out) {
    memset(out,0,sizeof *out);
    if ((unsigned)stage > AVX2 || m->n <= 0 || m->n > NF || (tier != DEV && tier != RELEASE)) return -1;
    CFG cfg[NF];
    for (int i = 0; i < m->n; ++i) if (!inspect(&m->fn[i],&cfg[i],m->n)) return -1;
    uint8_t *mem = mmap(NULL,CAP,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if (mem == MAP_FAILED) return -1;
    Buf a;
    a.stage = tier == DEV ? LINEAR : stage;
    a.code = mem; a.pc = a.nfix = 0; a.stats = &out->stats;
    unsigned emitted = 0, reachable = 1;
    while (reachable & ~emitted) {
        int i = __builtin_ctz(reachable & ~emitted);
        emitted |= 1u << i;
        int begin = a.nfix;
        if (tier == DEV) emit(&a,&m->fn[i],&cfg[i],DEV,i);
        else {
            Fn f = m->fn[i];
            if (!optimize(m,&f,&cfg[i],a.stats,stage)) goto fail;
            int bytes = stage >= SSE2 ? vectorize(&f,stage,a.code+a.pc,CAP-a.pc) : 0;
            if (bytes < 0) goto fail;
            if (bytes) {
                a.labels[i*NB] = a.pc;
                a.pc += bytes;
                a.stats->vector_bits = stage == AVX2 ? 256 : 128;
            } else emit(&a,&f,&cfg[i],RELEASE,i);
        }
        /* Only compile functions still reachable after inlining. */
        for (int k = begin; k < a.nfix; ++k) reachable |= 1u << (a.fixes[k].label/NB);
    }
    for (int k = 0; k < a.nfix; ++k) patch(&a,a.fixes[k].pos,a.labels[a.fixes[k].label]);
    if (mprotect(mem,CAP,PROT_READ|PROT_EXEC)) goto fail;
    out->mem = mem; out->capacity = CAP; out->bytes = a.pc; out->run = (Entry)mem;
    return 0;
fail:
    munmap(mem,CAP);
    return -1;
}

void dispose(Image *out) {
    if (out->mem) munmap(out->mem,out->capacity);
    memset(out,0,sizeof *out);
}

int compile(const Module *m, Tier tier, Image *out) {
    return compile_stage(m,tier,__builtin_cpu_supports("avx2") ? AVX2 : SSE2,out);
}
