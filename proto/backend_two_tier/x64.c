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
    bool calls;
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

/* SSA interference with edge-local phi uses. Values crossing a call may
 * only live in preserved registers or slots. Prefer two-address operands
 * and phi arguments; rank frequently used loop values ahead of cold ones. */
static void color(const Fn *f, const CFG *g, Plan *p, Stats *s) {
    Bits in[NB] = {0}, graph[NV] = {0}, prefer[NV] = {0};
    unsigned allowed[NV] = {0};
    int score[NV] = {0};
    bool changed;
    do {
        changed = false;
        for (int b = f->nb-1; b >= 0; --b) {
            Bits live = outgoing(f,g,b,in);
            for (int j = f->b[b].n-1; j >= 0; --j) {
                int id = ID(f,b,j);
                Ins i = f->ins[id];
                remove_bit(&live,id);
                if (i.op != PHI)
                    for (int k = 0; k < 3 && i.v[k]; ++k) insert(&live,i.v[k]);
            }
            if (memcmp(&in[b],&live,sizeof live)) { in[b] = live; changed = true; }
        }
    } while (changed);
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        int id = ID(f,b,j);
        Op op = f->ins[id].op;
        if (op == LIT) p->loc[id] = -id;
        else if (op <= LOAD64 || op == CALL) allowed[id] = POOL;
        if (op == CALL) p->calls = true;
        if (op == ARG) score[id] += 64; /* Preserve incoming ABI locations. */
    }
    EACH_BLOCK(f,b) {
        Bits live = outgoing(f,g,b,in);
        int weight = 1;
        Ins t = term(f,b);
        for (int e = 0; e < edges(t); ++e)
            if (dominates(g,succ(t,e),b)) weight = 10;
        for (int j = f->b[b].n-1; j >= 0; --j) {
            int id = ID(f,b,j);
            Ins i = f->ins[id];
            remove_bit(&live,id);
            if (allowed[id]) {
                EACH_BIT(live,x) {
                    if (i.op == CALL) allowed[x] &= SAVED;
                    insert(&graph[id],x);
                    insert(&graph[x],id);
                }
            }
            for (int k = 0; k < 3 && i.v[k]; ++k) {
                int x = i.v[k];
                score[x] += weight;
                if (i.op != PHI) insert(&live,x);
                if (i.op == PHI || ((k == 0 || commutes(i.op)) && i.op >= ADD && i.op <= ROR32)) {
                    insert(&prefer[id],x);
                    insert(&prefer[x],id);
                }
            }
        }
    }
    for (;;) {
        int id = 0;
        for (int x = 1; x <= f->n; ++x) if (allowed[x] && !p->loc[x]) {
            if (!id || score[x] > score[id]) id = x;
        }
        if (!id) break;
        unsigned avail = allowed[id], want = 0;
        EACH_BIT(graph[id],x) {
            int r = p->loc[x];
            if (r > 0 && r < SLOT) avail &= ~(1u << r);
        }
        EACH_BIT(prefer[id],x) {
            int r = p->loc[x];
            if (r > 0 && r < SLOT) want |= 1u << r;
        }
        if (!avail) {
            p->loc[id] = SLOT + p->slots++;
            ++s->spills;
            continue;
        }
        if (f->ins[id].op == ARG) want |= 1u << args[f->ins[id].k];
        if (avail & want) { avail &= want; ++s->coalesced; }
        if (avail & ~SAVED) avail &= ~SAVED;
        p->loc[id] = __builtin_ctz(avail);
        p->saved |= (1u << p->loc[id]) & SAVED;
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

static void arith(Buf *a, Ins i, int d, int x, int y) {
    int r = reg(d) ? d : AX;
    if (commutes(i.op) && (r == y || (x < 0 && y >= 0 && r != x))) {
        int tmp = x; x = y; y = tmp;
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
        if (i.op == SHL || i.op == ROR32) {
            rr(a,i.op == SHL,0xc1,i.op == SHL ? 4 : 1,r);
            byte(a,i.k);
        } else if (i.op == MUL) {
            int src = materialize(a,y,R10);
            rex(a,true,r,0,src);
            byte(a,0x0f); byte(a,0xaf);
            byte(a,modrm(3,r,src));
        } else {
            int ext = i.op == SUB ? 5 : i.op == XOR ? 6 : 0;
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

static void emit(Buf *a, const Fn *f, const CFG *g, Tier tier, int index) {
    a->f = f; a->g = g; a->base = index*NB;
    memset(&a->p,0,sizeof a->p);
    Plan *p = &a->p;
    if (tier == RELEASE) color(f,g,p,a->stats);
    else {
        /* Dev: location is a direct function of the SSA id, no liveness
         * or selection pass. Even loop backedges can be emitted on sight. */
        p->calls = true;
        p->slots = FIELDS + f->n;
        for (int id = 1; id <= f->n; ++id)
            p->loc[id] = f->ins[id].op == LIT ? -id : SLOT + FIELDS + id-1;
    }
    EACH_BLOCK(f,b) {
        a->labels[a->base+b] = a->pc;
        if (!b) prologue(a);
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins i = f->ins[id];
            int d = p->loc[id], x = p->loc[i.v[0]], y = p->loc[i.v[1]], z = p->loc[i.v[2]];
            switch (i.op) {
            case ARG: case PHI: break;
            case LIT: move(a,d,-id); break;
            case COPY: move(a,d,x); break;
            case ADD: case SUB: case MUL: case XOR: case SHL: case ADD32: case ROR32:
                arith(a,i,d,x,y); break;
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
            case BLT: case BEQ: conditional(a,b,i,x,y); break;
            case RET: epilogue(a,x); break;
            }
        }
    }
}

int compile(const Module *m, Tier tier, Image *out) {
    memset(out,0,sizeof *out);
    if (m->n <= 0 || m->n > NF || (tier != DEV && tier != RELEASE)) return -1;
    CFG cfg[NF];
    for (int i = 0; i < m->n; ++i) if (!inspect(&m->fn[i],&cfg[i],m->n)) return -1;
    uint8_t *mem = mmap(NULL,CAP,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if (mem == MAP_FAILED) return -1;
    Buf a;
    a.code = mem; a.pc = a.nfix = 0; a.stats = &out->stats;
    unsigned emitted = 0, reachable = 1;
    while (reachable & ~emitted) {
        int i = __builtin_ctz(reachable & ~emitted);
        emitted |= 1u << i;
        int begin = a.nfix;
        if (tier == DEV) emit(&a,&m->fn[i],&cfg[i],DEV,i);
        else {
            Fn f = m->fn[i];
            if (!optimize(m,&f,&cfg[i],a.stats)) goto fail;
            emit(&a,&f,&cfg[i],RELEASE,i);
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
