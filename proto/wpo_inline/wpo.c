#include "wpo.h"
#include <string.h>

static void *zero(size_t n, size_t width) {
    void *p = calloc(n,width);
    CHECK(p);
    return p;
}
Id append(Fn *f, Row r) {
    if (f->n+1 >= f->cap) {
        f->cap = f->cap ? 2*f->cap : 16;
        f->r = realloc(f->r,f->cap*sizeof(Row));
        CHECK(f->r);
    }
    f->r[++f->n] = r;
    return f->n;
}
Id add_fn(Program *p, unsigned argc, bool pair, bool root) {
    if (p->n+1 >= p->cap) {
        p->cap = p->cap ? 2*p->cap : 16;
        p->f = realloc(p->f,p->cap*sizeof(Fn));
        CHECK(p->f);
    }
    Fn *f = &p->f[++p->n];
    *f = (Fn){.argc=argc,.pair=pair,.root=root};
    for (unsigned j = 0; j < argc; ++j) append(f,(Row){.op=ARG,.imm=j});
    return p->n;
}
Id rows(const Program *p) {
    Id n = 0;
    for (Id i = 1; i <= p->n; ++i) n += p->f[i].n;
    return n;
}
void release(Program *p) {
    for (Id i = 1; i <= p->n; ++i) free(p->f[i].r);
    free(p->f);
    *p = (Program){0};
}
static Row rename_row(Row r, const Id *map, Id offset) {
    for (unsigned j = 0; j < r.n; ++j) r.v[j] = map[r.v[j]];
    if (r.op == BLOCK || r.op == BR || r.op == JUMP) r.imm += offset;
    if (r.op == BR) r.other += offset;
    return r;
}
static Word fold(Op op, Word a, Word b) {
    switch (op) {
    case ADD: return a+b;
    case SUB: return a-b;
    case MUL: return a*b;
    case XOR: return a^b;
    case AND: return a&b;
    case LT: return a<b;
    default: abort();
    }
}
/* Transfer literal arguments, promote field projections directly into SSA,
 * then delete unused pure definitions. Reads and calls are kept even when
 * their values die: the transformation never assumes termination. */
static void simplify(Program *p, Fn *f, Stats *s) {
    Id *map = zero(f->n+1,sizeof(Id));
    Row *r = f->r;
    for (Id i = 1; i <= f->n; ++i) {
        Row t = rename_row(r[i],map,0);
        map[i] = i;
        Id a = t.v[0], b = t.v[1];
        if ((t.op == FST || t.op == SND) && r[a].op == PAIR) {
            map[i] = r[a].v[t.op == SND];
            ++s->fields;
        } else if (t.op >= ADD && t.op <= LT && r[a].op == K && r[b].op == K) {
            t = (Row){.op=K,.imm=fold(t.op,r[a].imm,r[b].imm)};
        } else if (t.op == PICK && r[a].op == K) {
            map[i] = t.v[r[a].imm ? 1 : 2];
        } else if (t.op == ICALL && r[a].op == K) {
            Word id = r[a].imm;
            CHECK(id && id <= p->n && p->f[id].target);
            t.op = CALL;
            t.imm = id;
            --t.n;
            for (unsigned j = 0; j < t.n; ++j) t.v[j] = t.v[j+1];
            ++s->devirt;
        }
        r[i] = t;
    }
    memset(map,0,(f->n+1)*sizeof(Id));
    for (Id i = f->n; i; --i) {
        Row *t = &r[i];
        if (!map[i] && t->op < CALL && t->op != BYTE) { t->op = DEAD; continue; }
        for (unsigned j = 0; j < t->n; ++j) map[t->v[j]] = 1;
    }
    Id n = 0;
    for (Id i = 1; i <= f->n; ++i) if (r[i].op != DEAD) {
        r[++n] = rename_row(r[i],map,0);
        map[i] = n;
    }
    f->n = n;
    free(map);
}

typedef struct { Word k[4]; unsigned seen, varying, keep; } Summary;
static bool exposed(const Fn *f) { return f->root || f->target; }
/* Meet all direct incoming arguments. Unresolved dispatch targets retain
 * their public ABI. A non-literal actual prevents specialization. */
static bool specialize(Program *p, Stats *s, bool *dirty) {
    Summary *sum = zero(p->n+1,sizeof(Summary));
    for (Id i = 1; i <= p->n; ++i) {
        Fn *f = &p->f[i];
        for (Id k = 1; k <= f->n; ++k) {
            Row t = f->r[k];
            if (t.op != CALL) continue;
            Summary *m = &sum[t.imm];
            for (unsigned j = 0; j < t.n; ++j) {
                Row a = f->r[t.v[j]];
                unsigned bit = 1u<<j;
                if (a.op != K || ((m->seen & bit) && m->k[j] != a.imm)) m->varying |= bit;
                m->seen |= bit;
                m->k[j] = a.imm;
            }
        }
    }
    bool changed = false;
    for (Id i = 1; i <= p->n; ++i) {
        Fn *f = &p->f[i];
        Summary *m = &sum[i];
        if (exposed(f)) { m->keep = (1u<<f->argc)-1; continue; }
        unsigned next = 0;
        for (Id k = 1; k <= f->n; ++k) {
            Row *a = &f->r[k];
            if (a->op != ARG) continue;
            unsigned bit = 1u<<a->imm;
            if (m->seen & ~m->varying & bit) {
                *a = (Row){.op=K,.imm=m->k[a->imm]};
                ++s->constants;
            } else {
                m->keep |= bit;
                a->imm = next++;
            }
        }
        if (f->argc != next) {
            s->dead_args += f->argc-next;
            f->argc = next;
            dirty[i] = changed = true;
        }
    }
    if (changed) for (Id i = 1; i <= p->n; ++i) {
        Fn *f = &p->f[i];
        for (Id k = 1; k <= f->n; ++k) {
            Row *t = &f->r[k];
            if (t->op != CALL) continue;
            unsigned n = 0;
            for (unsigned j = 0; j < t->n; ++j)
                if (sum[t->imm].keep & (1u<<j)) t->v[n++] = t->v[j];
            if (t->n != n) dirty[i] = true;
            t->n = n;
        }
    }
    free(sum);
    return changed;
}
static void propagate(Program *p, Stats *s) {
    bool *dirty = zero(p->n+1,sizeof(bool));
    for (unsigned round = 0; round < 4 && specialize(p,s,dirty); ++round) {
        for (Id i = 1; i <= p->n; ++i) if (dirty[i]) {
            simplify(p,&p->f[i],s);
            dirty[i] = false;
        }
    }
    free(dirty);
}

/* Vertex zero models unresolved dispatch. One hub avoids O(calls*targets)
 * edges. The explicit DFS stack bounds memory even for deep wrapper chains. */
static Id edge(Program *p, Id id, Id *at) {
    if (!id) {
        while (*at < p->n) if (p->f[++*at].target) return *at;
    } else {
        Fn *f = &p->f[id];
        while (*at < f->n) {
            Row t = f->r[++*at];
            if (t.op == CALL) return t.imm;
            if (t.op == ICALL) return 0;
        }
    }
    return UINT32_MAX;
}
typedef struct { Id index, low, at; bool pending, cycle; } Vertex;
static void order_scc(Program *p, Vertex *v, Id *order) {
    Id *dfs = zero(p->n+1,sizeof(Id)), *stack = zero(p->n+1,sizeof(Id));
    Id time = 0, depth = 0, sp = 0, count = 0;
    for (Id root = 0; root <= p->n; ++root) {
        if (v[root].index) continue;
        dfs[depth++] = root;
        while (depth) {
            Id x = dfs[depth-1];
            Vertex *a = &v[x];
            if (!a->index) {
                a->index = a->low = ++time;
                a->pending = true;
                stack[sp++] = x;
            }
            Id y = edge(p,x,&a->at);
            if (y != UINT32_MAX) {
                if (!v[y].index) dfs[depth++] = y;
                else if (v[y].pending && v[y].index < a->low) a->low = v[y].index;
                if (y == x) a->cycle = true;
                continue;
            }
            if (a->low == a->index) {
                bool many = stack[sp-1] != x;
                do {
                    y = stack[--sp];
                    v[y].pending = false;
                    v[y].cycle |= many;
                    if (y) order[count++] = y;
                } while (y != x);
            }
            if (--depth) {
                Vertex *parent = &v[dfs[depth-1]];
                if (a->low < parent->low) parent->low = a->low;
            }
        }
    }
    CHECK(count == p->n);
    free(dfs); free(stack);
}
static void prune(Program *p) {
    bool *live = zero(p->n+1,sizeof(bool));
    Id *q = zero(p->n+1,sizeof(Id)), len = 0;
    for (Id i = 1; i <= p->n; ++i) if (p->f[i].root) {
        q[len++] = i;
        live[i] = true;
    }
    for (Id i = 0; i < len; ++i) {
        Id at = 0, y;
        while ((y = edge(p,q[i],&at)) != UINT32_MAX)
            if (!live[y]) { q[len++] = y; live[y] = true; }
    }
    for (Id i = 1; i <= p->n; ++i) if (!live[i]) {
        free(p->f[i].r);
        p->f[i] = (Fn){0};
    }
    free(live); free(q);
}
static Id clone_body(Fn *out, const Fn *g, Row call) {
    Id *map = zero(g->n+1,sizeof(Id));
    for (Id i = 1; i < g->n; ++i) {
        Row t = g->r[i];
        if (t.op == ARG) map[i] = call.v[t.imm];
        else map[i] = append(out,rename_row(t,map,out->labels));
    }
    out->labels += g->labels;
    Id result = map[g->r[g->n].v[0]];
    free(map);
    return result;
}
static void inline_calls(Program *p, Fn *f, Vertex *v, Policy policy, Stats *s) {
    if (s->copied == s->copy_limit) return;
    Id first = 1;
    while (first <= f->n && f->r[first].op != CALL) ++first;
    if (first > f->n) return;
    Fn out = *f;
    out.r = NULL;
    out.n = out.cap = 0;
    Id *map = zero(f->n+1,sizeof(Id));
    for (Id k = 1; k <= f->n; ++k) {
        Row t = rename_row(f->r[k],map,0);
        if (t.op == CALL && !v[t.imm].cycle) {
            Fn *g = &p->f[t.imm];
            unsigned cost = g->n - 1; /* pessimistically charge even formal rows */
            unsigned limit = policy.small + (t.hot ? policy.bonus : 0);
            Id growth = cost ? cost-1 : 0;
            if (cost <= limit && g->n <= s->copy_limit-s->copied &&
                growth <= s->row_limit-s->peak) {
                s->copied += g->n;
                s->peak += growth;
                ++s->sites;
                map[k] = clone_body(&out,g,t);
                continue;
            }
        }
        map[k] = append(&out,t);
    }
    free(map); free(f->r);
    *f = out;
    simplify(p,f,s);
}
Stats optimize(Program *p, Policy policy) {
    Stats s = {.before=rows(p)};
    s.row_limit = s.before + (Word)s.before*policy.growth/100;
    s.copy_limit = (Word)s.before*policy.clone/100;
    /* At most two sets of four argument-meet rounds, one SCC traversal
     * and one bottom-up rewrite. Newly cloned sites aren't reconsidered. */
    for (Id i = 1; i <= p->n; ++i) simplify(p,&p->f[i],&s);
    propagate(p,&s);
    s.peak = rows(p);
    Vertex *v = zero(p->n+1,sizeof(Vertex));
    Id *order = zero(p->n+1,sizeof(Id));
    order_scc(p,v,order);
    for (Id i = 0; i < p->n; ++i) {
        Id id = order[i];
        if (v[id].cycle) ++s.recursive;
        inline_calls(p,&p->f[id],v,policy,&s);
    }
    free(v); free(order);
    propagate(p,&s);
    prune(p);
    s.after = rows(p);
    CHECK(s.after <= s.peak && s.peak <= s.row_limit && s.copied <= s.copy_limit);
    return s;
}
