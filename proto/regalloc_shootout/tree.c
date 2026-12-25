#include "mir.h"

// Each SSA live range is a connected subtree of the dominator tree.
// At a definition, already-colored neighbors form the live clique there.
// Visit a block before its dominated children; no graph is materialized.
static void visit(int b) {
    for (int p = block[b].first; p <= block[b].last; ++p) {
        Inst t = ir[p];
        if (t.op >= STORE) continue;
        unsigned free = legal[p];
        int victim = p;
        EACH(v, after[p]) {
            if (v == p) continue;
            int r = homes[0][v];
            if (r >= 0 && r < K) {
                if ((legal[p] & BIT(r)) && density[v] < density[victim]) victim = v;
                free &= ~BIT(r);
            }
        }
        // Evict a sparse dominating value globally. Its register has no
        // other live owner here, and removing its color cannot add conflicts.
        if (!free && victim != p) {
            free = BIT(homes[0][victim]);
            homes[0][victim] = slot(victim);
        }
        int prefer = hint[p];
        if (tied(t.op) || t.op == PHI) {
            int r = homes[0][t.x];
            if (r >= 0 && r < K && (free & BIT(r))) prefer = r;
            else if (commutes(t.op) || t.op == PHI) {
                r = homes[0][t.y];
                if (r >= 0 && r < K && (free & BIT(r))) prefer = r;
            }
        }
        homes[0][p] = choose(free, prefer, p);
    }
    for (int c = 1; c < nb; ++c) if (block[c].idom == b) visit(c);
}

void tree(void) {
    memset(region, 0, (n+1)*sizeof *region);
    memset(homes[0], -1, (n+1)*sizeof homes[0][0]);
    visit(0);
}
