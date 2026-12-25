#include "mir.h"

// Iterated register coalescing: degree and move counts describe the reduced
// graph. Preserve full adjacency to color optimistically in reverse order.
enum { READY, DEFER, DONE };
typedef struct { int a, b, state; } Move;
static Move moves[2*N];
static Set adj[N], simple, freeze, active;
static unsigned allowed[N], cost[N];
static int degree[N], related[N], parent[N], stack[N];
static int pending[2*N], head[N], next[4*N], count, todo;

static int root(int v) {
    while (v != parent[v]) {
        parent[v] = parent[parent[v]];
        v = parent[v];
    }
    return v;
}

static void affinity(int a, int b) {
    if (a == b || has(&adj[a], b)) return;
    int i = count++;
    moves[i] = (Move){a,b,READY};
    pending[todo++] = i;
    next[2*i] = head[a]; head[a] = 2*i;
    next[2*i+1] = head[b]; head[b] = 2*i+1;
    ++related[a];
    ++related[b];
}

static int first(Set *s) {
    for (int i = words-1; i >= 0; --i)
        if (s->bits[i]) return 64*i+63-__builtin_clzll(s->bits[i]);
    return 0;
}
static bool low(int a) { return degree[a] < __builtin_popcount(allowed[a]); }
static void classify(int v) {
    drop(&simple,v);
    drop(&freeze,v);
    if (low(v)) put(related[v] ? &freeze : &simple, v);
}
static void enable(int v) {
    for (int j = head[v]; j >= 0; j = next[j]) if (moves[j/2].state == DEFER) {
        moves[j/2].state = READY;
        pending[todo++] = j/2;
    }
}
static void decrement(int v) {
    if (--degree[v] == __builtin_popcount(allowed[v])-1) {
        classify(v);
        enable(v);
        EACH(u, adj[v]) if (has(&active,u)) enable(u);
    }
}
static void finish(int i, int a, int b) {
    moves[i].state = DONE;
    --related[a];
    --related[b];
    classify(a);
    classify(b);
}

// Briggs' conservative test with list constraints: only a low-degree
// neighbor with a superset of the common colors can safely be ignored.
static bool conservative(int a, int b, unsigned colors) {
    int left = __builtin_popcount(colors);
    if (degree[a]+degree[b] < left) return true;
    EACH(v, adj[a]) if (has(&active,v)) {
        if ((!low(v) || (colors & ~allowed[v])) && !--left) return false;
    }
    EACH(v, adj[b]) if (has(&active,v) && !has(&adj[a],v)) {
        if ((!low(v) || (colors & ~allowed[v])) && !--left) return false;
    }
    return true;
}

static void merge(int a, int b, unsigned common) {
    drop(&active,b);
    drop(&simple,b);
    drop(&freeze,b);
    parent[b] = a;
    allowed[a] = common;
    cost[a] += cost[b];
    related[a] += related[b];
    for (int j = head[b]; j >= 0;) {
        int k = next[j];
        next[j] = head[a];
        head[a] = j;
        j = k;
    }
    EACH(v, adj[b]) {
        drop(&adj[v], b);
        if (has(&adj[v], a)) {
            if (has(&active,v)) decrement(v);
        } else {
            put(&adj[a], v);
            put(&adj[v], a);
            degree[a] += has(&active,v);
        }
    }
    classify(a);
    enable(a);
}

static void coalesce(void) {
    int i = pending[--todo];
    if (moves[i].state == DONE) return;
    int a = root(moves[i].a), b = root(moves[i].b);
    unsigned common = allowed[a] & allowed[b];
    if (a == b || has(&adj[a], b) || !common) finish(i,a,b);
    else if (!conservative(a,b,common)) moves[i].state = DEFER;
    else {
        finish(i,a,b);
        merge(a,b,common);
    }
}

static int candidate(void) {
    int best = 0;
    EACH(v, active) if (!best || cost[v]*degree[best] < cost[best]*degree[v]) best = v;
    return best;
}

void color(void) {
    int top = 0;
    count = todo = 0;
    active = simple = freeze = (Set){0};
    memset(region, 0, (n+1)*sizeof *region);
    for (int i = 1; i <= n; ++i) {
        memset(&adj[i], 0, words*sizeof(uint64_t));
        parent[i] = i;
        head[i] = -1;
        related[i] = degree[i] = 0;
        cost[i] = weight[i];
        allowed[i] = legal[i];
        if (ir[i].op < STORE) put(&active,i);
    }
    EACH(i, active) {
        EACH(v, after[i]) if (v != i) {
            put(&adj[i], v);
            put(&adj[v], i);
            ++degree[i];
            ++degree[v];
        }
    }
    EACH(i, active) {
        Inst t = ir[i];
        if (t.op == PHI || tied(t.op)) affinity(i, t.x);
        if (t.op == PHI) affinity(i, t.y);
    }
    EACH(i, active) classify(i);
    while (first(&active)) {
        int v = first(&simple);
        if (!v && todo) { coalesce(); continue; }
        if (!v) {
            v = first(&freeze);
            if (!v) v = candidate();
            for (int j = head[v]; j >= 0; j = next[j]) {
                Move m = moves[j/2];
                if (m.state != DONE) finish(j/2,root(m.a),root(m.b));
            }
        }
        stack[top++] = v;
        drop(&active,v);
        drop(&simple,v);
        drop(&freeze,v);
        EACH(u, adj[v]) if (has(&active,u)) decrement(u);
    }
    while (top) {
        int v = stack[--top];
        unsigned free = allowed[v];
        EACH(u, adj[v]) if (has(&active,u) && homes[0][u] < K) free &= ~BIT(homes[0][u]);
        int prefer = hint[v];
        if (tied(ir[v].op)) {
            int x = root(ir[v].x);
            if (has(&active,x) && homes[0][x] < K && (free & BIT(homes[0][x]))) prefer = homes[0][x];
        }
        homes[0][v] = choose(free, prefer, v);
        put(&active,v);
    }
    for (int i = 1; i <= n; ++i) if (ir[i].op < STORE) {
        int c = homes[0][root(i)];
        homes[0][i] = c < K ? c : slot(i);
    }
}
