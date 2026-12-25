/* Independent certificate kernel. No solver state or solver algorithms.
   Only the original VC is trusted. Every trace and model field is hostile. */
#include "blade.h"
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>

/* Definitional CNF, in a stable order for resolution references. */
void axioms(const VC *v, void (*put)(int, const int *)) {
    put(1, (int[]){1});
    for (int i = 2; i <= v->n; ++i) {
        Node g = v->node[i];
        int x = g.x, y = g.y;
        if (g.op == AND) {
            put(2, (int[]){-i, x});
            put(2, (int[]){-i, y});
            put(3, (int[]){i, -x, -y});
        } else if (g.op == XOR) {
            put(3, (int[]){-i, x, y});
            put(3, (int[]){-i, -x, -y});
            put(3, (int[]){i, -x, y});
            put(3, (int[]){i, x, -y});
        }
    }
    for (int i = 0; i < v->nh; ++i) put(1, &v->hyp[i]);
}

static jmp_buf invalid;
static void need(bool b) { if (!b) longjmp(invalid, 1); }
static int truth(const int *b, int p) { return p < 0 ? !b[-p] : b[p]; }

/* Re-evaluate the original circuit, not its CNF. The finite graph of each
   uninterpreted function extends to a total function by defaulting to 0. */
static void model(const VC *v, const Model *m) {
    const int *u = m->value;
    int b[N+1] = {0, 1};
    need(m->z[0] == 0);
    for (int i = 1; i < v->nz; ++i)
        need(m->z[i] >= -(INT64_C(1)<<50) && m->z[i] <= (INT64_C(1)<<50));
    for (int i = 2; i <= v->n; ++i) {
        Node g = v->node[i];
        int x = g.x, y = g.y;
        switch (g.op) {
        case INPUT: need((unsigned)m->bit[i] <= 1); b[i] = m->bit[i]; break;
        case AND: b[i] = truth(b,x) && truth(b,y); break;
        case XOR: b[i] = truth(b,x) != truth(b,y); break;
        case DIFF: b[i] = m->z[x] - m->z[y] <= g.k; break;
        case EQ: b[i] = u[x] == u[y]; break;
        default: need(false);
        }
    }
    for (int i = 1; i <= v->nt; ++i) {
        Term a = v->term[i];
        if (a.guard) need(u[i] == u[truth(b,a.guard) ? a.x : a.y]);
        if (a.f) for (int j = 1; j < i; ++j) {
            Term c = v->term[j];
            if (c.f == a.f && u[c.x] == u[a.x] && u[c.y] == u[a.y]) need(u[i] == u[j]);
        }
    }
    for (int i = 0; i < v->nh; ++i) need(truth(b,v->hyp[i]));
}

static int db[L], start[C+1], used, count, cursor;
static const Result *proof;
static int token(void) {
    need(cursor < proof->len);
    int p = proof->trace[cursor++];
    need(p >= -C && p <= C); /* includes all IDs; safe to negate */
    return p;
}
static int index_of(int max) {
    int i = token();
    need(i > 0 && i <= max);
    return i;
}
static void append(int n, const int *a) {
    need(count < C && used + n < L);
    start[++count] = used;
    for (int j = 0; j < n; ++j) db[used++] = a[j];
    db[used++] = 0;
}

/* Set of disjuncts: reject tautologies, suppress duplicates. */
static int clause[N+1];
static void include(int p) {
    need(clause[abs(p)] != -p);
    clause[abs(p)] = p;
}
static void resolution(const VC *v) {
    for (int j = start[index_of(count)]; db[j]; ++j) include(db[j]);
    int p;
    while ((p = token())) {
        need(abs(p) <= v->n && clause[abs(p)] == -p);
        bool found = false;
        for (int j = start[index_of(count)]; db[j]; ++j) {
            if (db[j] == p) found = true;
            else include(db[j]);
        }
        need(found);
        clause[abs(p)] = 0;
    }
}

/* Farkas multipliers are all 1. Negation over integers swaps endpoints
   and changes k to -1-k. At most P signed 32-bit bounds fit in int64_t. */
static void farkas(const VC *v) {
    int coeff[Z] = {0}, p;
    int64_t k = 0;
    while ((p = token())) {
        need(abs(p) <= v->n);
        Node a = v->node[abs(p)];
        need(a.op == DIFF);
        coeff[a.x] += p > 0 ? 1 : -1;
        coeff[a.y] -= p > 0 ? 1 : -1;
        k += p > 0 ? (int64_t)a.k : -1LL-a.k;
        include(-p);
    }
    for (int i = 0; i < v->nz; ++i) need(!coeff[i]);
    need(k < 0);
}

/* Replay only justified merges. No congruence search in the checker. */
static void equality(const VC *v) {
    int u[T+1], op, d = index_of(v->n);
    Node goal = v->node[d];
    need(goal.op == EQ);
    include(d);
    for (int i = 1; i <= v->nt; ++i) u[i] = i;
    while ((op = token())) {
        int x, y;
        if (op == UNION) {
            int p = index_of(v->n);
            Node a = v->node[p];
            need(a.op == EQ);
            include(-p);
            x = a.x; y = a.y;
        } else if (op == READ) {
            x = index_of(v->nt);
            Term a = v->term[x];
            int b = token();
            need(a.guard && abs(b) == 1);
            include(-b * a.guard);
            y = b > 0 ? a.x : a.y;
        } else {
            need(op == CONG);
            x = index_of(v->nt); y = index_of(v->nt);
            Term a = v->term[x], b = v->term[y];
            need(a.f && a.f == b.f && u[a.x] == u[b.x] && u[a.y] == u[b.y]);
        }
        int old = u[x];
        for (int i = 1; i <= v->nt; ++i) if (u[i] == old) u[i] = u[y];
    }
    need(u[goal.x] == u[goal.y]);
}

bool check(const VC *v, const Result *r) {
    if (setjmp(invalid)) return false;
    if (r->verdict == SAT) {
        model(v, &r->model);
        return true;
    }
    need(r->verdict == UNSAT && r->len > 0 && r->len <= P);
    proof = r;
    count = used = cursor = 0;
    axioms(v, append);
    while (cursor < r->len) {
        memset(clause, 0, (v->n+1) * sizeof(int));
        switch (token()) {
        case RES: resolution(v); break;
        case FARKAS: farkas(v); break;
        case EUF: equality(v); break;
        default: need(false);
        }
        int a[N], n = 0;
        for (int i = 1; i <= v->n; ++i) if (clause[i]) a[n++] = clause[i];
        if (!n) return cursor == r->len;
        append(n, a);
    }
    return false;
}
