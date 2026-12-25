#include "mir.h"
#include <assert.h>

int n, nb, words;
Inst ir[N];
Block block[B];
Set after[N], before[N];
unsigned legal[N], weight[N], density[N];
int hint[N], region[N];
int16_t homes[N][N];

static void dominance(void) {
    assert(nb > 0 && nb < B);
    for (int b = 0; b < nb; ++b) {
        Block *bb = block + b;
        bb->dom = b ? BIT(nb)-1 : 1;
        assert(bb->np == (b ? 1 : 0) || (b && bb->np == 2));
        bb->body = bb->first;
        while (ir[bb->body].op == PHI) {
            assert(bb->np == 2);
            bb->body++;
        }
        assert(bb->body <= bb->last && ir[bb->last].op >= BR);
    }
    bool changed;
    do {
        changed = false;
        for (int b = 1; b < nb; ++b) {
            Block *bb = block + b;
            unsigned dom = block[bb->pred[0]].dom;
            if (bb->np == 2) dom &= block[bb->pred[1]].dom;
            dom |= BIT(b);
            changed |= bb->dom != dom;
            bb->dom = dom;
        }
    } while (changed);
    int owner[N];
    for (int b = 0; b < nb; ++b) {
        Block *bb = block + b;
        bb->idom = -1;
        unsigned d = bb->dom & ~BIT(b);
        for (int a = 0; a < nb; ++a) if (d == block[a].dom) bb->idom = a;
        assert(!b || bb->idom >= 0);
        for (int i = bb->first; i <= bb->last; ++i) owner[i] = b;
    }
    for (int b = 0; b < nb; ++b) {
        Block *bb = block + b;
        for (int p = bb->first; p <= bb->last; ++p) {
            for (int k = 0; k < 2; ++k) {
                int v = k ? ir[p].y : ir[p].x;
                if (!v) continue;
                int at = p < bb->body ? bb->pred[k] : b;
                assert(v > 0 && v <= n && ir[v].op < STORE);
                assert(block[at].dom & BIT(owner[v]));
                assert(p < bb->body || owner[v] != b || v < p);
            }
        }
    }
}

// Transfer phi operands on the incoming edge, not at the join. Process
// all definitions before adding any sources (including cyclic backedges).
static void live(void) {
    Set entry[B] = {0};
    bool change;
    do {
        change = false;
        for (int b = nb-1; b >= 0; --b) {
            Block *bb = block + b;
            Set s = {0};
            for (int j = 0; j < bb->ns; ++j) {
                int a = bb->succ[j];
                Set e = entry[a];
                for (int i = block[a].first; i < block[a].body; ++i) drop(&e, i);
                for (int i = block[a].first; i < block[a].body; ++i)
                    put(&e, phi_source(i, a, b));
                for (int w = 0; w < words; ++w) s.bits[w] |= e.bits[w];
            }
            for (int i = bb->last; i >= bb->first; --i) {
                after[i] = s;
                drop(&s, i);
                if (ir[i].op != PHI) {
                    if (ir[i].x) put(&s, ir[i].x);
                    if (ir[i].y) put(&s, ir[i].y);
                }
                before[i] = s;
                if (i == bb->body && memcmp(&s, &entry[b], sizeof s)) {
                    entry[b] = s;
                    change = true;
                }
            }
        }
    } while (change);
}

void prepare(void) {
    words = n/64 + 1;
    dominance();
    live();
    for (int i = 1; i <= n; ++i) {
        legal[i] = ALL;
        weight[i] = 1;
        density[i] = 1;
        hint[i] = -1;
    }
    for (int b = 0; b < nb; ++b) {
        for (int i = block[b].first; i <= block[b].last; ++i) {
            Inst t = ir[i];
            unsigned mask = clobber(t.op);
            EACH(v, after[i]) {
                ++density[v];
                if (v != i) legal[v] &= ~mask;
            }
            if (t.op == ARG) hint[i] = DI;
            if (t.op == CALL || t.op == MUL || t.op == DIV) hint[i] = AX;
            if (t.op == RET || t.op == MUL || t.op == DIV) hint[t.x] = AX;
            if (t.op == CALL) hint[t.x] = DI;
            if (t.op == SHL) hint[t.y] = CX;
            unsigned cost = BIT(2 * block[b].depth);
            if (t.x) weight[t.x] += cost;
            if (t.y) weight[t.y] += cost;
        }
    }
    // Weighted uses per live point (fixed point, one unit = 1/N).
    for (int v = 1; v <= n; ++v) density[v] = N * weight[v] / density[v];
}
