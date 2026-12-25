#include "mir.h"

// Split intervals at block boundaries and after fixed-register instructions.
// A spilled segment competes again at the next split with its old register
// as a second-chance hint. Edge moves reconcile different assignments.
static int last_reg[N], end[N], order[N];

static void scan(int first, int last) {
    int count = 0, owner[K] = {0};
    int16_t *loc = homes[first];
    EACH(v, before[first]) {
        end[v] = 2*first;
        order[count++] = v;
    }
    for (int p = first; p <= last; ++p) {
        region[p] = first;
        Inst t = ir[p];
        if (t.op != PHI) {
            if (t.x) end[t.x] = 2*p;
            if (t.y) end[t.y] = 2*p;
        }
        if (t.op < STORE) {
            end[p] = 2*p + 1;
            order[count++] = p;
        }
    }
    EACH(v, after[last]) end[v] = 2*last + 2;
    for (int i = 0; i < count; ++i) {
        int v = order[i];
        bool in = has(&before[first], v);
        int start = in ? 2*first : 2*v+1;
        unsigned mask = ALL;
        if (v != last && has(&after[last], v)) mask &= ~clobber(ir[last].op);
        unsigned free = mask;
        int victim = -1, sparse = v;
        for (int r = 0; r < K; ++r) {
            if (!(mask & BIT(r))) continue;
            int u = owner[r];
            if (!u || end[u] < start) continue;
            free &= ~BIT(r);
            if ((end[u]-start)*weight[sparse] > (end[sparse]-start)*weight[u]) {
                victim = r;
                sparse = u;
            }
        }
        int prefer = last_reg[v];
        if (!in && tied(ir[v].op)) {
            int r = loc[ir[v].x];
            if (r < K && (free & BIT(r))) prefer = r;
        }
        int r = choose(free, prefer, v);
        if (!free && victim >= 0) {
            r = victim;
            int u = owner[r];
            loc[u] = slot(u);
        }
        loc[v] = r;
        if (r < K) {
            owner[r] = v;
            last_reg[v] = r;
        }
    }
}

void linear(void) {
    memcpy(last_reg, hint, (n+1)*sizeof *hint);
    for (int b = 0; b < nb; ++b) {
        int first = block[b].first;
        for (int i = first; i <= block[b].last; ++i) {
            if (clobber(ir[i].op) || i == block[b].last) {
                scan(first, i);
                first = i+1;
            }
        }
    }
}
