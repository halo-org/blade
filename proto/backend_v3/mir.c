#include "internal.h"

int append(Fn *f, int b, Ins i) {
    assert(b >= 0 && b < NB && f->n + 1 < NV);
    if (b >= f->nb) f->nb = b + 1;
    int id = ++f->n;
    f->ins[id] = i;
    Block *block = &f->b[b];
    block->id[block->n++] = id;
    return id;
}

static bool value(Op op) {
    return op == CALL || op == GET || op <= LOAD64;
}

static int arity(Op op) {
    switch (op) {
    case ARG: case LIT: case JMP: case GET: return 0;
    case COPY: case SHL32: case SHR32: case UDIV: case SHL: case ROR32: case PUT: case CAN_INC: case RET: return 1;
    case STORE64: case CALL: return 3;
    default: return 2;
    }
}

/* Validate dominance including phi operands, which are used on edges. */
bool inspect(const Fn *f, CFG *g, int nf) {
    if (f->nb <= 0 || f->nb > NB || f->n <= 0 || f->n >= NV) return false;
    memset(g, 0, sizeof(*g));
    int pos[NV] = {0};
    unsigned initialized = 0, reachable = 1;
    EACH_BLOCK(f,b) {
        if (f->b[b].n <= 0 || f->b[b].n > f->n) return false;
        bool prefix = true;
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            if (id <= 0 || id > f->n || pos[id]) return false;
            pos[id] = j + 1;
            g->home[id] = b;
            Ins i = f->ins[id];
            if ((unsigned)i.op > RET || (i.op >= JMP) != (j+1 == f->b[b].n)) return false;
            if (i.op == ARG && (!prefix || b || i.k >= 3)) return false;
            if (i.op == PHI && (!prefix || !b)) return false;
            if (i.op != ARG && i.op != PHI) prefix = false;
            if ((i.op == SHL && i.k >= 64) || ((i.op == SHL32 || i.op == SHR32 || i.op == ROR32) && i.k >= 32)) return false;
            if (i.op == UDIV && !i.k) return false;
            if (i.op == CALL && i.k >= (unsigned)nf) return false;
            if (i.op == CALL) g->calls = true;
            if (i.op == PUT || i.op == GET) {
                g->fields = true;
                if (i.k >= FIELDS) return false;
                if (!b && i.op == PUT) initialized |= 1u << i.k;
                if (i.op == GET && !(initialized >> i.k & 1)) return false;
            }
        }
        Ins t = term(f,b);
        for (int e = 0; e < edges(t); ++e) {
            int d = succ(t,e);
            if (!d || d >= f->nb || g->count[d] == 2 || (e && succ(t,0) == d)) return false;
            g->pred[d][g->count[d]++] = b;
        }
        g->dom[b] = b ? (1u << f->nb)-1 : 1;
    }
    bool changed;
    do {
        changed = false;
        for (int b = 1; b < f->nb; ++b) {
            unsigned dom = g->dom[b];
            for (int p = 0; p < g->count[b]; ++p) {
                int a = g->pred[b][p];
                dom &= g->dom[a];
                if ((reachable >> a & 1) && !(reachable >> b & 1)) {
                    reachable |= 1u << b;
                    changed = true;
                }
            }
            dom |= 1u << b;
            changed |= dom != g->dom[b];
            g->dom[b] = dom;
        }
    } while (changed);
    if (reachable != (1u << f->nb)-1) return false;
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        Ins i = f->ins[ID(f,b,j)];
        if (i.op == PHI && g->count[b] != 2) return false;
        for (int a = 0; a < 3; ++a) {
            int x = i.v[a];
            if (a >= arity(i.op)) {
                if (x) return false;
                continue;
            }
            if (x <= 0 || x > f->n || !pos[x] || !value(f->ins[x].op)) return false;
            int use = i.op == PHI ? g->pred[b][a] : b;
            if (!dominates(g, g->home[x], use)) return false;
            if (i.op != PHI && g->home[x] == b && pos[x] > j) return false;
        }
    }
    return true;
}

/* Transitive closure on the bounded direct-call graph identifies all
 * nontrivial SCCs and self loops. Never expand an edge into a recursive
 * component. Revisit cloned calls only up to NF rounds and 64 new rows. */
static void inline_calls(const Module *m, Fn *f, Stats *s) {
    unsigned reach[NF] = {0};
    for (int i = 0; i < m->n; ++i) {
        const Fn *from = &m->fn[i];
        EACH_BLOCK(from,b) EACH_INS(from,b,j) {
            Ins t = from->ins[ID(from,b,j)];
            if (t.op == CALL) reach[i] |= 1u << t.k;
        }
    }
    for (int k = 0; k < m->n; ++k) for (int i = 0; i < m->n; ++i)
        if (reach[i] & (1u << k)) reach[i] |= reach[k];
    int limit = f->n + 64;
    for (int round = 0; round < m->n; ++round) {
        bool again = false;
        EACH_BLOCK(f,b) {
            Block old = f->b[b];
            f->b[b].n = 0;
            for (int j = 0; j < old.n; ++j) {
                int id = old.id[j];
                Ins *call = &f->ins[id];
                if (call->op == CALL) {
                    const Fn *leaf = &m->fn[call->k];
                    bool recursive = (reach[call->k] >> call->k) & 1;
                    s->rejected_recursive += recursive;
                    bool ok = !recursive && leaf->nb == 1 && leaf->n <= 24 &&
                              f->n + leaf->n < NV && f->n + leaf->n <= limit;
                    EACH_INS(leaf,0,k) {
                        Op op = leaf->ins[ID(leaf,0,k)].op;
                        if (op > ROR32 && op != CALL && op != RET) ok = false;
                    }
                    if (ok) {
                        int map[NV] = {0};
                        EACH_INS(leaf,0,k) {
                            int x = ID(leaf,0,k);
                            Ins c = leaf->ins[x];
                            for (int a = 0; a < 3; ++a) c.v[a] = map[c.v[a]];
                            if (c.op == ARG) map[x] = call->v[c.k];
                            else if (c.op == RET) *call = (Ins){COPY, {c.v[0]}, 0};
                            else map[x] = append(f,b,c);
                            again |= c.op == CALL;
                        }
                        ++s->inlined;
                    }
                }
                Block *out = &f->b[b];
                out->id[out->n++] = id;
            }
        }
        if (!again) break;
    }
}

/* Scalar replacement: split fields, seed joins with phis, then thread the
 * reaching definition through single-predecessor blocks. DCE prunes unused
 * join parameters. No field reference can escape into a load or call. */
static bool promote(Fn *f, const CFG *g, Stats *s) {
    for (int field = 0; field < FIELDS; ++field) {
        int first[NB] = {0}, last[NB] = {0};
        EACH_BLOCK(f,b) EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins i = f->ins[id];
            if (i.op == PUT && i.k == (Word)field) last[b] = i.v[0];
        }
        if (!last[0]) continue;
        ++s->promoted;
        EACH_BLOCK(f,b) if (g->count[b] == 2) {
            if (f->n + 1 >= NV) return false;
            Block *block = &f->b[b];
            memmove(block->id+1, block->id, (size_t)block->n * sizeof(int));
            ++block->n;
            block->id[0] = first[b] = ++f->n;
            if (!last[b]) last[b] = first[b];
        }
        for (int b = 1; b < f->nb; ++b) if (g->count[b] == 1) {
            int p = g->pred[b][0];
            while (!last[p]) p = g->pred[p][0];
            first[b] = last[p];
            if (!last[b]) last[b] = first[b];
        }
        EACH_BLOCK(f,b) {
            int cur = first[b];
            if (g->count[b] == 2)
                f->ins[cur] = (Ins){PHI, {last[g->pred[b][0]], last[g->pred[b][1]]}, 0};
            EACH_INS(f,b,j) {
                Ins *i = &f->ins[ID(f,b,j)];
                if (i->k != (Word)field) continue;
                if (i->op == PUT) cur = i->v[0];
                if (i->op == GET) *i = (Ins){COPY, {cur}, 0};
            }
        }
    }
    return true;
}

static bool constant(const Fn *f, int id) { return id && f->ins[id].op == LIT; }

static Word eval(Op op, Word a, Word b, Word k) {
    switch (op) {
    case ADD: return a + b;
    case ADD32: return (uint32_t)(a + b);
    case SUB: return a - b;
    case MUL: return a * b;
    case XOR: return a ^ b;
    case OR: return a | b;
    case SHL32: return (uint32_t)a << k;
    case SHR32: return (uint32_t)a >> k;
    case ULT: return a < b;
    case UDIV: return a / k;
    case SHL: return a << k;
    case ROR32: return (uint32_t)(((uint32_t)a >> k) | ((uint32_t)a << ((32-k)&31)));
    default: assert(0); return 0;
    }
}

static void simplify(Fn *f, Ins *i, Stats *s) {
    int x = i->v[0], y = i->v[1];
    if (i->op < ADD || i->op > ROR32) return;
    if (constant(f,x) && (!y || constant(f,y))) {
        Word v = eval(i->op, f->ins[x].k, y ? f->ins[y].k : 0, i->k);
        *i = (Ins){LIT, {0}, v};
        ++s->folded;
        return;
    }
    // Only combine complementary 32-bit shifts of the same SSA value.
    if (i->op == OR) {
        Ins a=f->ins[x], b=f->ins[y];
        if (b.op == SHR32) { Ins tmp=a; a=b; b=tmp; }
        if (a.op==SHR32 && b.op==SHL32 && a.v[0]==b.v[0] && a.k+b.k==32) {
            *i=(Ins){ROR32,{a.v[0]},a.k};
            ++s->formed;
            return;
        }
    }
    if (commutes(i->op) && (constant(f,x) || (x > y && !constant(f,y)))) {
        i->v[0] = y;
        i->v[1] = x;
        x = i->v[0]; y = i->v[1];
    }
    if (!constant(f,y)) return;
    Word n = f->ins[y].k;
    if (!n && (i->op == ADD || i->op == SUB || i->op == XOR)) {
        *i = (Ins){COPY, {x}, 0};
        ++s->folded;
    } else if (i->op == MUL && !(n & (n-1))) {
        if (n < 2) *i = (Ins){COPY, {n ? x : y}, 0};
        else *i = (Ins){SHL, {x}, __builtin_ctzll(n)};
        ++s->reduced;
    }
}

static int resolve(const Fn *f, int id) {
    while (id && f->ins[id].op == COPY) id = f->ins[id].v[0];
    return id;
}

static void gvn(Fn *f, const CFG *g, Stats *s) {
    int bucket[256] = {0}, next[NV];
    /* Visit ancestors first, even for MIR in non-layout order. */
    for (int depth = 1; depth <= f->nb; ++depth) EACH_BLOCK(f,b) {
        if (__builtin_popcount(g->dom[b]) != depth) continue;
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            Ins *i = &f->ins[id];
            if (i->op == PHI) continue;
            for (int a = 0; a < 3; ++a) i->v[a] = resolve(f,i->v[a]);
            simplify(f,i,s);
            if (i->op != LIT && !(i->op >= ADD && i->op <= ROR32)) continue;
            unsigned h = (i->op * 53 + i->v[0] * 17 + i->v[1] + i->k) & 255;
            for (int x = bucket[h]; x; x = next[x]) {
                Ins p = f->ins[x];
                if (dominates(g,g->home[x],b) && p.op == i->op && p.k == i->k &&
                    p.v[0] == i->v[0] && p.v[1] == i->v[1]) {
                    *i = (Ins){COPY, {x}, 0};
                    ++s->common;
                    break;
                }
            }
            if (i->op != COPY) { next[id] = bucket[h]; bucket[h] = id; }
        }
    }
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        Ins *i = &f->ins[ID(f,b,j)];
        for (int a = 0; a < 3; ++a) i->v[a] = resolve(f,i->v[a]);
    }
}

/* An unsigned x < n on a dominating true edge proves both x is in
 * bounds and x + 1 cannot wrap. Never infer this at a join of both arms. */
static bool proved(const Fn *f, const CFG *g, int b, Ins i) {
    int x = i.v[0], y = i.v[1];
    if (constant(f,x) && (i.op == CAN_INC || constant(f,y)))
        return f->ins[x].k < (y ? f->ins[y].k : UINT64_MAX);
    EACH_BLOCK(f,a) {
        Ins t = term(f,a);
        if (t.op != BLT || t.v[0] != x || (y && t.v[1] != y)) continue;
        int yes = succ(t,0);
        if (g->count[yes] == 1 && dominates(g,yes,b)) return true;
    }
    return false;
}

static void mark(const Fn *f, int id, bool *live) {
    if (!id || live[id]) return;
    live[id] = true;
    for (int a = 0; a < 3; ++a) mark(f,f->ins[id].v[a],live);
}

static void dce(Fn *f, const CFG *g, Stats *s) {
    bool live[NV] = {0};
    EACH_BLOCK(f,b) EACH_INS(f,b,j) {
        int id = ID(f,b,j);
        Ins i = f->ins[id];
        if ((i.op == BOUNDS || i.op == CAN_INC) && proved(f,g,b,i)) {
            if (i.op == BOUNDS) ++s->bounds;
            else ++s->increments;
        } else if (i.op >= STORE64 && i.op != GET && i.op != PUT) mark(f,id,live);
    }
    EACH_BLOCK(f,b) {
        int n = 0;
        EACH_INS(f,b,j) {
            int id = ID(f,b,j);
            if (live[id]) ID(f,b,n++) = id;
            else ++s->dead;
        }
        f->b[b].n = n;
    }
}

static int before_jump(Fn *f, CFG *g, int b, Ins op) {
    int id = ++f->n;
    Block *block = &f->b[b];
    block->id[block->n] = block->id[block->n-1];
    block->id[block->n-1] = id;
    ++block->n;
    f->ins[id] = op;
    g->home[id] = b;
    return id;
}

// Replace (init + n*step)*scale by a second wrapping induction variable.
// Require a dedicated preheader and literal seed, stride and scale. Reuse
// the multiply's id so all existing users keep their SSA references.
static void strength(Fn *f, CFG *g, int pre, int head, int tail, unsigned loop, Stats *s) {
    int back = g->pred[head][1] == tail;
    EACH_BLOCK(f,b) if (loop & (1u << b)) EACH_INS(f,b,j) {
        if (f->n + 3 >= NV) return;
        int id = ID(f,b,j);
        Ins op = f->ins[id];
        if (op.op != MUL || !constant(f,op.v[1])) continue;
        int index = op.v[0];
        Ins phi = f->ins[index];
        if (phi.op != PHI || g->home[index] != head || !constant(f,phi.v[!back])) continue;
        Ins inc = f->ins[phi.v[back]];
        if (inc.op != ADD || inc.v[0] != index || !constant(f,inc.v[1])) continue;
        Word k = f->ins[op.v[1]].k;
        Word seed = f->ins[phi.v[!back]].k * k, delta = f->ins[inc.v[1]].k * k;
        int init = before_jump(f,g,pre,(Ins){LIT,{0},seed});
        int stride = before_jump(f,g,pre,(Ins){LIT,{0},delta});
        int next = before_jump(f,g,tail,(Ins){ADD,{id,stride},0});
        Block *from = &f->b[b], *to = &f->b[head];
        --from->n;
        memmove(from->id+j,from->id+j+1,(from->n-j)*sizeof(int));
        memmove(to->id+1,to->id,to->n*sizeof(int));
        to->id[0] = id;
        ++to->n;
        g->home[id] = head;
        f->ins[id] = (Ins){PHI,{back ? init : next, back ? next : init},0};
        ++s->induction;
        if (b != head) --j;
    }
}

static void licm(Fn *f, CFG *g, Stats *s, Stage stage) {
    EACH_BLOCK(f,tail) {
        Ins t = term(f,tail);
        for (int e = 0; e < edges(t); ++e) {
            int head = succ(t,e);
            if (!dominates(g,head,tail) || g->count[head] != 2) continue;
            int pre = g->pred[head][g->pred[head][0] == tail];
            if (term(f,pre).op != JMP) continue;
            unsigned loop = 1u << head, todo = 1u << tail;
            while (todo & ~loop) {
                int b = __builtin_ctz(todo & ~loop);
                loop |= 1u << b;
                for (int k = 0; k < g->count[b]; ++k) todo |= 1u << g->pred[b][k];
            }
            bool moved;
            do {
                moved = false;
                EACH_BLOCK(f,b) if ((loop >> b) & 1) {
                    int n = 0;
                    // The header executes even on a zero-trip loop. Only
                    // hoist an invariant check before the first effect.
                    bool eager = stage >= LOOPS && b == head;
                    EACH_INS(f,b,j) {
                        int id = ID(f,b,j);
                        Ins i = f->ins[id];
                        bool pure = i.op == LIT || (i.op >= ADD && i.op <= ROR32);
                        for (int k = 0; k < 2; ++k)
                            if (i.v[k] && !dominates(g,g->home[i.v[k]],pre)) pure = false;
                        bool guard = eager && i.op == BOUNDS &&
                            dominates(g,g->home[i.v[0]],pre) && dominates(g,g->home[i.v[1]],pre);
                        if (!guard && i.op >= LOAD8) eager = false;
                        if (pure || guard) {
                            if (guard) ++s->hoisted_bounds;
                            Block *p = &f->b[pre];
                            p->id[p->n] = p->id[p->n - 1];
                            p->id[p->n - 1] = id;
                            ++p->n;
                            g->home[id] = pre;
                            ++s->hoisted;
                            moved = true;
                        } else ID(f,b,n++) = id;
                    }
                    f->b[b].n = n;
                }
            } while (moved);
            if (stage >= LOOPS) strength(f,g,pre,head,tail,loop,s);
        }
    }
}

bool optimize(const Module *m, Fn *f, CFG *g, Stats *s, Stage stage) {
    // A leaf without fields needs no inlining or promotion and its incoming
    // CFG is already validated. Keep the post-optimization validation gate.
    if (g->calls) inline_calls(m,f,s);
    if (g->fields && !promote(f,g,s)) return false;
    if ((g->calls || g->fields) && !inspect(f,g,m->n)) return false;
    gvn(f,g,s);
    dce(f,g,s);
    licm(f,g,s,stage);
    return inspect(f,g,m->n);
}
