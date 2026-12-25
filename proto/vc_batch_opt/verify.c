#include "goals.h"
#include "kernel.h"
#include <string.h>

/* Reconstruct the circuit from the trusted request, never from a proof
 * or a cache hit. Solver and kernel use independent type namespaces. */
bool verify(Request q, const int *trace, unsigned length) {
    _Static_assert(G_INPUT == 0 && G_AND == 1 && G_XOR == 2 && G_DIFF == 3 && G_EQ == 4,
                   "kernel gate numbering");
    _Static_assert(sizeof(Gate) == 16 && sizeof(Term) == 16, "four i32 per row");
    Circuit c;
    Replay a;
    Rows r = statement(q);
    if (r.n > BVARS || r.nt > TERMS || r.nh > HT || r.nz > TERMS) return false;
    c.n = r.n; c.nt = r.nt; c.nh = r.nh;
    memcpy(c.gate+1, r.gate, r.n*sizeof(Gate));
    memcpy(c.term+1, r.term, r.nt*sizeof(Term));
    memcpy(c.hyp, r.hyp, r.nh*sizeof(int));
    return refute(&c, trace, length, &a) != 0;
}
