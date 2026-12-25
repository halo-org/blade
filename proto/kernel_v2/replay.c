#include "kernel.h"
// T20 wire: resolution (1), signed difference cycle (2), or explained EUF (3).
#define TAKE(x) do { NEED(p < n); (x) = proof[p++]; } while (0)
#define INDEX(x,m) do { TAKE(x); NEED((unsigned)(x)-1 < (unsigned)(m)); } while (0)
#define PUSH(x) do { NEED(used < LITS); a->db[used++] = (x); } while (0)
#define BEGIN() do { NEED(count < CLAUSES); a->start[++count] = used; } while (0)
_Static_assert(LITS >= 4*CLAUSES, "space for all initial clauses");
#define AXIOM(...) do { int16_t row[] = {__VA_ARGS__,0}; BEGIN(); \
    __builtin_memcpy(a->db+used, row, sizeof row); used += sizeof row / sizeof *row; } while (0)
static int literal(int x, int limit) { return x && (unsigned)x + limit <= 2u*limit; }
static int root(const uint8_t *u, int x) { while (u[x]) x = u[x]; return x; }
static int add(Replay *a, int lit) {
    int i = lit < 0 ? -lit : lit;
    if (a->clause[i] == -lit) return 0;
    a->clause[i] = lit;
    return 1;
}
size_t refute(const Circuit *v, const int *proof, size_t n, Replay *restrict a) {
    NEED(v && proof && a && n <= 65536 && v->n > 0 && v->n <= BVARS);
    NEED((unsigned)v->nt <= TERMS && (unsigned)v->nh <= HT && !v->gate[1].op);
    int used = 0, count = 0;
    AXIOM(1);
    for (int i = 2; i <= v->n; ++i) {
        Gate t = v->gate[i]; int x=t.x, y=t.y;
        if (t.op == G_AND || t.op == G_XOR) {
            NEED(literal(x,i-1) && literal(y,i-1));
            if (t.op == G_AND) { AXIOM(-i,x); AXIOM(-i,y); AXIOM(i,-x,-y); }
            else { AXIOM(-i,x,y); AXIOM(-i,-x,-y); AXIOM(i,-x,y); AXIOM(i,x,-y); }
        } else if (t.op == G_DIFF) { NEED((unsigned)x < TERMS && (unsigned)y < TERMS); }
        else if (t.op == G_EQ) { NEED(x>0 && y>0 && x<=v->nt && y<=v->nt); }
        else NEED(!t.op);
    }
    for (int i = 1; i <= v->nt; ++i) {
        Term t = v->term[i];
        if (t.f || t.guard) NEED(t.x>0 && t.y>0 && t.x<i && t.y<i);
        if (t.guard) NEED(!t.f && literal(t.guard,v->n));
    }
    for (int i=0; i<v->nh; ++i) { NEED(literal(v->hyp[i],v->n)); AXIOM(v->hyp[i]); }
    size_t p=0, steps=0;
    for (int i=1; i<=v->n; ++i) a->clause[i]=0;
    while (p < n) {
        int op, id, b, x, y;
        TAKE(op); ++steps;
        if (op == CHAIN) {
            int pivot=0;
            do {
                INDEX(id,count);
                int matched = !pivot;
                for (int j=a->start[id]; a->db[j]; ++j) {
                    int lit=a->db[j];
                    if (lit == pivot) matched=1;
                    else NEED(lit != -pivot && add(a,lit));
                }
                NEED(matched);
                if (pivot) a->clause[__builtin_abs(pivot)]=0;
                TAKE(pivot);
                NEED(!pivot || (literal(pivot,v->n) && a->clause[__builtin_abs(pivot)] == -pivot));
            } while (pivot);
        } else if (op == CYCLE) {
            int coeff[TERMS]={0}; int64_t sum=0;
            for (;;) {
                TAKE(b); if (!b) break;
                NEED(literal(b,v->n) && add(a,-b));
                Gate t=v->gate[__builtin_abs(b)]; NEED(t.op==G_DIFF);
                coeff[t.x] += b>0 ? 1 : -1; coeff[t.y] -= b>0 ? 1 : -1;
                sum += b>0 ? t.k : -1LL-t.k;
            }
            int active=0;
            for (int i=0; i<TERMS; ++i) active |= coeff[i];
            NEED(!active && sum < 0);
        } else {
            NEED(op == EXPLAIN); INDEX(id,v->n);
            Gate goal=v->gate[id]; NEED(goal.op == G_EQ && add(a,id));
            uint8_t u[TERMS+1]={0};
            for (;;) {
                TAKE(b); if (!b) break;
                if (b == MERGE) {
                    INDEX(id,v->n); Gate t=v->gate[id];
                    NEED(t.op==G_EQ && add(a,-id)); x=t.x; y=t.y;
                } else if (b == READ) {
                    INDEX(x,v->nt); Term t=v->term[x]; TAKE(b);
                    NEED(t.guard && (b==1 || b==-1) && add(a,-b*t.guard));
                    y=b>0 ? t.x : t.y;
                } else {
                    NEED(b==SAME_FN); INDEX(x,v->nt); INDEX(y,v->nt);
                    Term l=v->term[x], r=v->term[y];
                    NEED(l.f && l.f==r.f && root(u,l.x)==root(u,r.x) && root(u,l.y)==root(u,r.y));
                }
                x = root(u,x); y = root(u,y);
                if (x != y) u[x] = y;
            }
            NEED(root(u,goal.x)==root(u,goal.y));
        }
        BEGIN();
        for (int i=1; i<=v->n; ++i) if (a->clause[i]) { PUSH(a->clause[i]); a->clause[i]=0; }
        if (a->start[count]==used) return p==n ? steps : 0;
        PUSH(0);
    }
    return 0;
}
