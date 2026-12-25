#include "mir.h"
#include <assert.h>

// Allocated MIR. Every instruction is a pre-copy list, one physical op,
// then post-copies. Edge bundles contain only parallel-copy resolution.
// R10 and R11 are never homes; RBP addresses the spill frame.
enum { ZERO = -1 };
typedef struct { int src, dst; } Copy;
typedef struct { int x, y, dst, mid, len; Copy seq[3*N]; } Plan;
static Plan plan;
static Stats total;
static unsigned saves;

static void emit(int src, int dst) {
    if (src == dst) return;
    if (src >= MEM && dst >= MEM) {
        emit(src, T0);
        src = T0;
    }
    if (dst >= MEM) ++total.stores;
    else if (src >= MEM) ++total.loads;
    else if (src != ZERO) ++total.moves;
    assert(plan.len < 3*N);
    plan.seq[plan.len++] = (Copy){src,dst};
}

static int reg(int loc, int tmp) {
    if (loc < MEM) return loc;
    emit(loc, tmp);
    return tmp;
}

static void select_op(int p) {
    Inst t = ir[p];
    int x = t.x ? home(p,t.x) : -1;
    int y = t.y ? home(p,t.y) : -1;
    int dst = t.op < STORE ? home(p,p) : -1;
    int out = dst >= MEM ? T0 : dst;
    plan.len = 0;
    if (tied(t.op)) {
        if (out == y && commutes(t.op)) { int tmp = x; x = y; y = tmp; }
        if ((out == y && x != y) || (t.op == SHL && out == CX)) out = T0;
        emit(x, out);
        x = out;
        if (t.op == SHL) { emit(y, CX); y = CX; }
        else if (t.y) y = reg(y, T1);
    } else if (t.op == MUL || t.op == DIV) {
        if (y == AX || y == DX || y >= MEM) { emit(y, T1); y = T1; }
        emit(x, AX);
        x = out = AX;
        if (t.op == DIV) emit(ZERO, DX);
    } else if (t.op == ARG) out = DI;
    else if (t.op == CALL || t.op == RET) {
        int fixed = t.op == CALL ? DI : AX;
        emit(x, fixed);
        x = fixed;
        if (t.op == CALL) out = AX;
    } else {
        if (t.x) x = reg(x, T0);
        if (t.y) y = reg(y, T1);
    }
    plan.x = x;
    plan.y = y;
    plan.dst = out;
    plan.mid = plan.len;
    if (dst >= 0) emit(out, dst);
}

static int incoming(int b, int from, int v) {
    if (b >= 0 && v >= block[b].first && v < block[b].body)
        return phi_source(v, b, from);
    return v;
}

static void parallel(int p, int q, int b, int from) {
    Copy pending[N];
    int len = 0;
    plan.len = 0;
    EACH(v, before[q]) {
        int src = home(p, incoming(b,from,v)), dst = home(q,v);
        if (src != dst) pending[len++] = (Copy){src,dst};
    }
    while (len) {
        int i;
        for (i = 0; i < len; ++i) {
            int j = 0;
            while (j < len && pending[j].src != pending[i].dst) ++j;
            if (j == len) break;
        }
        if (i < len) {
            emit(pending[i].src, pending[i].dst);
            pending[i] = pending[--len];
        } else {
            // Save one cycle source. Stack-to-stack expansion uses T0 only.
            int old = pending[0].src;
            emit(old, T1);
            for (int j = 0; j < len; ++j) if (pending[j].src == old) pending[j].src = T1;
        }
    }
}

// Symbolic checker independent of allocator graphs, hints and legal masks.
// Cell contents are SSA names; use -1 for the known zero high dividend.
static int cell[MEM+N];
static bool writable(int r) {
    return r >= 0 && r < MEM+N && (r < BX || r >= K || (saves & BIT(r)));
}

static bool valid_home(int r, int v) {
    return (r < K || r == slot(v)) && writable(r);
}

static bool init(int p, const Set *s) {
    memset(cell, 0, sizeof cell);
    EACH(v, *s) {
        int r = home(p,v);
        if (!valid_home(r,v) || cell[r]) return false;
        cell[r] = v;
    }
    return true;
}

static bool replay(int first, int last) {
    for (int i = first; i < last; ++i) {
        int a = plan.seq[i].src, d = plan.seq[i].dst;
        if (!writable(d) || (a >= MEM && d >= MEM)) return false;
        if (a == ZERO) cell[d] = ZERO;
        else {
            if (a < 0 || a >= MEM+N || !cell[a]) return false;
            cell[d] = cell[a];
        }
    }
    return true;
}

static bool verify_op(int p) {
    if (!init(p, &before[p]) || !replay(0, plan.mid)) return false;
    Inst t = ir[p];
    int x = plan.x, y = plan.y, d = plan.dst;
    if (t.x && (x < 0 || x >= MEM)) return false;
    if (t.y && (y < 0 || y >= MEM)) return false;
    if (t.op < STORE && (!writable(d) || d >= MEM)) return false;
    bool swapped = commutes(t.op) && cell[x] == t.y && cell[y] == t.x;
    if (!swapped && ((t.x && cell[x] != t.x) || (t.y && cell[y] != t.y))) return false;
    if (tied(t.op) && d != x) return false;
    if (t.op == SHL && y != CX) return false;
    if (t.op == ARG && d != DI) return false;
    if (t.op == RET && x != AX) return false;
    if (t.op == CALL) {
        if (x != DI || d != AX) return false;
        for (int i = AX; i <= R9; ++i) cell[i] = 0;
        cell[T0] = cell[T1] = 0;
    }
    if (t.op == DIV || t.op == MUL) {
        if (x != AX || d != AX || (t.op == DIV && cell[DX] != ZERO)) return false;
        cell[DX] = 0;
    }
    if (t.op < STORE) cell[d] = p;
    if (!replay(plan.mid, plan.len)) return false;
    EACH(v, after[p]) {
        int r = home(p,v);
        if (!valid_home(r,v) || cell[r] != v) return false;
    }
    return true;
}

static bool verify_edge(int p, int q, int b, int from) {
    if (!init(p, &after[p]) || !replay(0, plan.len)) return false;
    EACH(v, before[q]) {
        int r = home(q,v);
        int expected = v;
        if (b >= 0 && ir[v].op == PHI && v >= block[b].first && v < q)
            expected = block[b].pred[1] == from ? ir[v].y : ir[v].x;
        if (!valid_home(r,v) || cell[r] != expected) return false;
    }
    return true;
}

static void save_home(int p, int v) {
    int r = home(p,v);
    if (r >= BX && r < K) saves |= BIT(r);
}

bool lower(Stats *stats, bool verify) {
    // This mask specifies matching callee saves on entry and restores on
    // every RET. Verify each written nonvolatile register against the mask.
    saves = 0;
    for (int i = 1; i <= n; ++i) {
        if (ir[i].op < STORE) save_home(i,i);
        if (region[i] == i) EACH(v, before[i]) save_home(i,v);
    }
    total = (Stats){.saves = __builtin_popcount(saves)};
    for (int b = 0; b < nb; ++b) {
        Block bb = block[b];
        for (int i = bb.body; i <= bb.last; ++i) {
            select_op(i);
            if (verify && !verify_op(i)) return false;
            if (i < bb.last && region[i] != region[i+1]) {
                parallel(i, i+1, -1, b);
                if (verify && !verify_edge(i, i+1, -1, b)) return false;
            }
        }
        for (int j = 0; j < bb.ns; ++j) {
            int a = bb.succ[j], q = block[a].body;
            parallel(bb.last, q, a, b);
            if (verify && !verify_edge(bb.last, q, a, b)) return false;
        }
    }
    *stats = total;
    return true;
}

void negative_tests(void) {
    unsigned errors = 0;
    for (int b = 0; b < nb; ++b) {
        Block bb = block[b];
        for (int i = bb.body; i <= bb.last; ++i) {
            select_op(i);
            if (saves) {
                unsigned mask = saves;
                saves = 0;
                if (!verify_op(i)) errors |= 64;
                saves = mask;
            }
            if (ir[i].op == SHL) {
                plan.y = R8;
                if (!verify_op(i)) errors |= 1;
            } else if (tied(ir[i].op)) {
                plan.dst = T1;
                if (!verify_op(i)) errors |= 2;
            } else if (ir[i].op == CALL) {
                // Give a live-through value a caller-clobbered home.
                EACH(v, after[i]) if (v != i) {
                    int16_t *r = &homes[region[i]][v];
                    int saved = *r;
                    *r = R9;
                    select_op(i);
                    if (!verify_op(i)) errors |= 4;
                    *r = saved;
                }
            } else if (ir[i].op == DIV) {
                --plan.mid;
                if (!verify_op(i)) errors |= 8;
            }
            if (ir[i].x && ir[i].y && ir[i].x != ir[i].y) {
                int16_t *row = homes[region[i]];
                int save = row[ir[i].x];
                row[ir[i].x] = row[ir[i].y];
                if (!init(i, &before[i])) errors |= 16;
                row[ir[i].x] = save;
            }
        }
        for (int j = 0; j < bb.ns; ++j) {
            int a = bb.succ[j], q = block[a].body;
            parallel(bb.last, q, a, b);
            if (plan.len) {
                plan.len = 0;
                if (!verify_edge(bb.last, q, a, b)) errors |= 32;
            }
        }
    }
    if (errors != 127) abort();
}
