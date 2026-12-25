#include "quant.h"
#include <assert.h>
#include <string.h>

static Forall rel(int lo, int hi, int a, int x, int b, int y, int k) {
    return (Forall){lo, hi, {a,x}, {b,y}, k, false};
}

static Forall eq(int lo, int hi, int a, int b) {
    return (Forall){lo, hi, {a,0}, {b,0}, 0, true};
}

static void premise(Problem *p, Forall q) { p->rule[p->nr++] = q; }

static void exchange(int *a, int i, int j, bool lose) {
    int t = a[i];
    a[i] = a[j];
    if (!lose) a[j] = t;
}

/* Three layouts per family and a fourth, faulty layout. The solver only
   sees the resulting immutable problem, never the example ID or verdict. */
void example(Problem *p, int id) {
    assert(id >= 0 && id < 40);
    bool bug = id >= 30;
    int layout = id/10, n = (int[]){8, 13, 20, 16}[layout];
    int lo = 1 + layout, hi = n - lo, mid = n/2;
    *p = (Problem){.arrays = 4, .width = n};
    for (int a = 0; a < p->arrays; ++a)
        for (int i = 0; i < n; ++i) p->cell[a][i] = 1 + a*n + i;
    int *next = p->cell[1], *src = p->cell[2];
    switch (id%10) {
    case 0: /* A sorted prefix remains sorted after appending a tail. */
        premise(p, rel(0,hi-1, 0,0,0,1,0));
        memcpy(next, p->cell[0], n*sizeof(int));
        next[hi-bug] = src[hi];
        p->goal = rel(lo,hi-1, 1,0,1,1,0);
        break;
    case 1: /* Merge runs: adjacent ordering includes the join edge. */
        premise(p, rel(lo,mid-1, 0,0,0,1,0));
        premise(p, rel(mid,hi-1, 0,0,0,1,0));
        if (!bug) premise(p, rel(mid-1,mid, 0,0,0,1,0));
        p->goal = rel(lo,hi-1, 0,0,0,1,0);
        break;
    case 2: /* Allocator loop: stores preserve metadata left of the run. */
    case 3: /* Symmetric frame to the right (one-past-end clobber). */
        premise(p, eq(0, lo, 3, 0));
        premise(p, eq(hi, n, 3, 0));
        memcpy(next, p->cell[3], n*sizeof(int));
        for (int i = lo; i < hi; ++i) next[i] = src[i];
        if (bug) {
            int i = id%10 == 2 ? lo-1 : hi;
            next[i] = src[i];
        }
        p->goal = id%10 == 2 ? eq(0,lo,1,0) : eq(hi,n,1,0);
        break;
    case 4: /* Quicksort partition swaps a pivot with the split slot. */
    case 5: /* Insertion rotates through adjacent swaps. */
        memcpy(next, p->cell[0], n*sizeof(int));
        if (id%10 == 4) exchange(next, mid-1, hi-1, bug);
        else for (int i = lo; i < hi-1; ++i) exchange(next, i, i+1, bug && i == mid);
        p->bag = true;
        p->goal = eq(lo,hi,1,0);
        break;
    case 6: /* Three triggered layers of per-lane resource accounting. */
        premise(p, rel(0,bug ? hi-1 : n, 2,0,3,0,1));
        premise(p, eq(0,n,1,2));
        premise(p, rel(0,n, 0,0,1,0,2));
        p->goal = rel(lo,hi, 0,0,3,0,3);
        break;
    case 7: /* Copy a shifted slice into a buffer; staged values respect limits. */
        premise(p, rel(0,n-1, 2,1,3,0,-1));
        premise(p, eq(0,n,0,2));
        for (int i = lo; i < hi; ++i) next[i] = p->cell[0][i+1];
        if (bug) next[hi-1] = p->cell[0][hi-1];
        p->goal = rel(lo,hi, 1,0,3,0,-1);
        break;
    case 8: /* Bump pointer after n allocations of at most stride bytes. */
    case 9: { /* Backward induction: minimum spacing in a sorted slab. */
        int backward = id%10 == 9, stride = (backward ? -2 : 64) * (1+layout);
        premise(p, rel(lo,hi, 0,!backward,0,backward,stride));
        p->goal = rel(0,1, 0,backward ? lo : hi,0,backward ? hi : lo,
                      stride * (hi-lo) - bug);
        break;
    }
    }
}
