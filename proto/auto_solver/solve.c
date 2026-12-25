#include "blade.h"
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

/* Untrusted, fixed-size solver. The checker never sees this state. */
typedef struct { int n, *p; } Clause;
static struct {
    const VC *v;
    Result *r;
    Stats stats;
    int nc, used, level, size, head;
    int watch[2*N+1], value[N+1], depth[N+1], reason[N+1], trail[N];
    bool seen[N+1];
    double score[N+1], bump;
    int ndiff, neq, diff[N], eq[N];
} s;
static Clause db[C+1];
static int pool[L], next[2*C+2];
static jmp_buf exhausted;

static void emit(int x) {
    if (s.r->len == P) longjmp(exhausted, 1);
    s.r->trace[s.r->len++] = x;
}

/* Watch keys 2*id and 2*id+1 track slots 0 and 1. */
static void attach(int p, int w) {
    next[w] = s.watch[N+p];
    s.watch[N+p] = w;
}

static void put(int n, const int *p) {
    if (s.nc == C || s.used + n >= L) longjmp(exhausted, 1);
    int id = ++s.nc;
    db[id] = (Clause){n, pool+s.used};
    memcpy(db[id].p, p, n * sizeof(int));
    s.used += n+1; /* same capacity accounting as checker */
    if (n >= 2) {
        attach(p[0], 2*id);
        attach(p[1], 2*id+1);
    }
}

static int value(int p) { return p < 0 ? -s.value[-p] : s.value[p]; }
static int level(int p) { return s.depth[abs(p)]; }

static bool assign(int p, int cause) {
    if (value(p)) return value(p) > 0;
    int x = abs(p);
    s.value[x] = p > 0 ? 1 : -1;
    s.reason[x] = cause;
    s.depth[x] = s.level;
    s.trail[s.size++] = p;
    return true;
}

static int propagate(void) {
    while (s.head < s.size) {
        int *link = &s.watch[N-s.trail[s.head++]];
        while (*link) {
            int w = *link, slot = w & 1;
            Clause c = db[w/2];
            int other = c.p[1-slot];
            if (value(other) <= 0) {
                int j = 2;
                while (j < c.n && value(c.p[j]) < 0) ++j;
                if (j < c.n) {
                    *link = next[w];
                    int p = c.p[j];
                    c.p[j] = c.p[slot];
                    c.p[slot] = p;
                    attach(p, w);
                    continue;
                }
                if (!assign(other, w/2)) return w/2;
            }
            link = &next[w];
        }
    }
    return 0;
}

static void undo(int to) {
    while (s.size && level(s.trail[s.size-1]) > to)
        s.value[abs(s.trail[--s.size])] = 0;
    if (s.head > s.size) s.head = s.size;
    s.level = to;
}

static void highest(int *p, int n) {
    for (int i = 1; i < n; ++i) if (level(p[i]) > level(p[0])) {
        int tmp = p[0]; p[0] = p[i]; p[i] = tmp;
    }
}

/* Resolve backwards to the first UIP; at level zero resolve all the
   way to the empty clause. The proof needs no learned-clause literals. */
static bool learn(int id) {
    int a[N], n = 1, open = 0, cursor = s.size, pivot = 0;
    ++s.stats.conflicts;
    emit(RES); emit(id);
    for (;;) {
        Clause c = db[id];
        for (int i = 0; i < c.n; ++i) {
            int p = c.p[i], x = abs(p);
            if (p == pivot || s.seen[x]) continue;
            s.seen[x] = true;
            s.score[x] += s.bump;
            if (level(p) == s.level) ++open;
            else a[n++] = p;
        }
        if (!open) break;
        do { pivot = s.trail[--cursor]; } while (!s.seen[abs(pivot)]);
        s.seen[abs(pivot)] = false;
        if (!--open && s.level) break;
        id = s.reason[abs(pivot)];
        emit(pivot); emit(id);
    }
    emit(0);
    if (!s.level) return false;
    a[0] = -pivot;
    for (int i = 1; i < n; ++i) s.seen[abs(a[i])] = false;
    highest(a+1, n-1);
    undo(n > 1 ? level(a[1]) : 0);
    put(n, a);
    assign(a[0], s.nc);
    s.bump *= 1.05;
    if (s.bump > 1e80) {
        s.bump *= 1e-80;
        for (int i = 1; i <= s.v->n; ++i) s.score[i] *= 1e-80;
    }
    return true;
}

/* Theories return true premises of a contradiction. Watch the latest
   two levels so the clause remains active across nonchronological jumps. */
static int lemma(int *premises, int n) {
    int k = 0;
    for (int i = 0; i < n; ++i) {
        int p = premises[i];
        if (!s.seen[abs(p)]) {
            s.seen[abs(p)] = true;
            premises[k++] = -p;
        }
    }
    for (int i = 0; i < k; ++i) s.seen[abs(premises[i])] = false;
    highest(premises, k);
    highest(premises+1, k-1);
    undo(level(premises[0]));
    put(k, premises);
    return s.nc;
}

/* Difference constraints are edges y -> x of weight k. A negative cycle
   supplies a Farkas certificate; otherwise potentials give an integer model. */
static int arithmetic(void) {
    const VC *v = s.v;
    int64_t *z = s.r->model.z;
    int parent[Z], why[Z], last = 0;
    memset(z, 0, v->nz * sizeof(*z));
    for (int round = 0; round < v->nz; ++round) {
        last = -1;
        for (int j = 0; j < s.ndiff; ++j) {
            int p = s.diff[j], b = value(p);
            if (!b) continue;
            Node a = v->node[p];
            int x = b > 0 ? a.x : a.y, y = b > 0 ? a.y : a.x;
            int64_t candidate = z[y] + (b > 0 ? a.k : -1LL-a.k);
            if (z[x] > candidate) {
                z[x] = candidate;
                parent[x] = y;
                why[x] = p*b;
                last = x;
            }
        }
        if (last < 0) {
            int64_t zero = z[0];
            for (int i = 0; i < v->nz; ++i) z[i] -= zero;
            return 0;
        }
    }
    for (int j = 0; j < v->nz; ++j) last = parent[last];
    int p[Z], n = 0, x = last;
    emit(FARKAS);
    do {
        emit(p[n++] = why[x]);
        x = parent[x];
    } while (x != last);
    emit(0);
    ++s.stats.cycles;
    return lemma(p, n);
}

/* Proof forest: each parent link remembers a merge and the earlier
   links justifying it. Slice the log to explain a single disequality. */
typedef struct { uint64_t set[(T+63)/64]; } Deps;
typedef struct { Deps deps; int op, x, y; } Merge;
static Merge merges[T];
static int parent[T+1], why[T+1], nm;

static int root(int t, Deps *deps) {
    while (parent[t] != t) {
        if (deps) for (int j = 0; j < (T+63)/64; ++j)
            deps->set[j] |= merges[why[t]].deps.set[j];
        t = parent[t];
    }
    return t;
}

static bool merge(int a, int b, int op, int x, int y) {
    Deps deps = {{0}};
    int i = root(a, &deps), j = root(b, &deps);
    if (i == j) return false;
    if (op == CONG) {
        Term l = s.v->term[a], r = s.v->term[b];
        root(l.x, &deps); root(l.y, &deps);
        root(r.x, &deps); root(r.y, &deps);
    }
    deps.set[nm/64] |= UINT64_C(1) << (nm%64);
    parent[i] = j;
    why[i] = nm;
    merges[nm++] = (Merge){deps, op, x, y};
    return true;
}

static int explanation(int d) {
    int p[T], n = 0;
    Deps deps = {{0}};
    Node goal = s.v->node[d];
    root(goal.x, &deps); root(goal.y, &deps);
    p[n++] = -d;
    emit(EUF); emit(d);
    for (int i = 0; i < nm; ++i) if (deps.set[i/64] >> (i%64) & 1) {
        Merge m = merges[i];
        emit(m.op); emit(m.x);
        if (m.op != UNION) emit(m.y);
        if (m.op == UNION) p[n++] = m.x;
        if (m.op == READ) p[n++] = s.v->term[m.x].guard * m.y;
    }
    emit(0);
    ++s.stats.explanations;
    return lemma(p, n);
}

static int equality(void) {
    const VC *v = s.v;
    nm = 0;
    for (int i = 1; i <= v->nt; ++i) parent[i] = i;
    for (int i = 0; i < s.neq; ++i) {
        int p = s.eq[i];
        Node a = v->node[p];
        if (value(p) > 0) merge(a.x, a.y, UNION, p, 0);
    }
    for (int i = 1; i <= v->nt; ++i) {
        Term t = v->term[i];
        if (t.guard && value(t.guard)) {
            int b = value(t.guard);
            merge(i, b > 0 ? t.x : t.y, READ, i, b);
        }
    }
    bool changed;
    do {
        changed = false;
        for (int i = 1; i <= v->nt; ++i) {
            Term a = v->term[i];
            if (!a.f) continue;
            for (int j = 1; j < i; ++j) {
                Term b = v->term[j];
                if (a.f == b.f && root(a.x,NULL) == root(b.x,NULL) &&
                    root(a.y,NULL) == root(b.y,NULL))
                    changed |= merge(i, j, CONG, i, j);
            }
        }
    } while (changed);
    for (int i = 1; i <= v->nt; ++i) s.r->model.value[i] = root(i, NULL);
    for (int i = 0; i < s.neq; ++i) {
        int p = s.eq[i];
        Node a = v->node[p];
        if (value(p) < 0 && root(a.x,NULL) == root(a.y,NULL)) return explanation(p);
    }
    return 0;
}

static int decide(void) {
    int best = 0;
    for (int i = 2; i <= s.v->n; ++i)
        if (!s.value[i] && (!best || s.score[i] > s.score[best])) best = i;
    return best;
}

static int search(void) {
    int conflict = 0, budget = 64, left = budget;
    for (int i = 1; i <= s.nc; ++i) {
        if (db[i].n == 1 && !assign(db[i].p[0], i)) { conflict = i; break; }
    }
    for (;;) {
        if (!conflict) conflict = propagate();
        if (!conflict && s.ndiff) conflict = arithmetic();
        if (!conflict && s.v->nt) conflict = equality();
        if (conflict) {
            if (!learn(conflict)) return UNSAT;
            conflict = 0;
            if (!--left) {
                undo(0);
                ++s.stats.restarts;
                budget += budget/2;
                left = budget;
            }
        } else {
            int p = decide();
            if (!p) {
                for (int i = 1; i <= s.v->n; ++i) s.r->model.bit[i] = value(i) > 0;
                return SAT;
            }
            ++s.level;
            ++s.stats.decisions;
            assign(-p, 0);
        }
    }
}

Stats solve(const VC *v, Result *out) {
    s.stats = (Stats){0};
    s.nc = s.used = s.level = s.head = s.size = s.ndiff = s.neq = 0;
    memset(s.watch + N-v->n, 0, (2*v->n+1)*sizeof(int));
    memset(s.value, 0, (v->n+1)*sizeof(int));
    memset(s.seen, 0, (v->n+1)*sizeof(bool));
    memset(s.score, 0, (v->n+1)*sizeof(double));
    s.v = v; s.r = out; s.bump = 1;
    out->verdict = UNKNOWN;
    out->len = 0;
    memset(&out->model, 0, sizeof(out->model));
    if (setjmp(exhausted)) return s.stats;
    axioms(v, put);
    for (int i = 2; i <= v->n; ++i) {
        if (v->node[i].op == DIFF) s.diff[s.ndiff++] = i;
        if (v->node[i].op == EQ) s.eq[s.neq++] = i;
    }
    out->verdict = search();
    if (!check(v,out)) out->verdict = UNKNOWN;
    return s.stats;
}
