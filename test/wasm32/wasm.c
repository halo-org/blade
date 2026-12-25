#include "wasm.h"
#include <string.h>

typedef struct {
    uint8_t *p;
    size_t n, cap, last;
    int error, wide, index[NF], args[NF], type[NF];
    WasmStats stats;
} Out;
static void emit(Out *o, unsigned v) {
    if (o->n < o->cap) o->p[o->n++] = (uint8_t)v;
    else o->error = 1;
}
static void uleb(Out *o, uint64_t u) {
    while (u >= 128) { emit(o, u | 128); u >>= 7; }
    emit(o, u);
}
static void sleb(Out *o, int64_t x) {
    while (x < -64 || x > 63) { emit(o, (unsigned)x | 128); x >>= 7; }
    emit(o, (unsigned)x & 127);
}
static void pair(Out *o, unsigned op, unsigned operand) {
    emit(o, op); uleb(o, operand);
}
static void lit(Out *o, uint64_t v, int wide) {
    emit(o, wide ? 0x42 : 0x41); sleb(o, wide ? (int64_t)v : (int32_t)v);
}
static size_t begin(Out *o, unsigned section) {
    if (section) emit(o, section);
    emit(o, 0); return o->n;
}
static void finish(Out *o, size_t start) {
    if (o->error) return;
    size_t n = o->n - start, more = 0;
    for (size_t t = n; t >= 128; t >>= 7) ++more;
    if (more > o->cap - o->n) { o->error = 1; return; }
    if (more) memmove(o->p + start + more, o->p + start, n);
    o->n = start - 1; uleb(o, n); o->n += n;
}
static void name(Out *o, const char *s) {
    uleb(o, strlen(s)); while (*s) emit(o, *s++);
}
static void set(Out *o, int id) {
    pair(o, 0x21, id); o->last = o->n;
}
static void get(Out *o, int id) {
    if (!o->error && o->n == o->last && o->n >= 2 && id < 128 &&
        o->p[o->n-1] == id && o->p[o->n-2] == 0x21) {
        o->p[o->n-2] = 0x22; o->last = 0; /* local.set/get -> local.tee */
    } else pair(o, 0x20, id);
}

typedef struct { int lo, hi, loop; } Scope;
typedef struct {
    const Fn *f;
    Out *out;
    int live[NB], pred[NB][2], np[NB], use[NV], mark[NV], local[NV], vector[NV];
    int field[FIELDS], last, ns, nesting, busy[NV];
    Scope scope[NB*2], stack[NB*2];
} Plan;
static int arity(Ins i, const Out *o) {
    switch (i.op) {
    case ARG: case LIT: case JMP: case GET: return 0;
    case COPY: case SHL: case ROR32: case PUT: case CAN_INC: case RET:
    case SHR: case POPCNT: case SPLAT8: case SPLAT32: case MASK8: case LANE: return 1;
    case STORE64: case STORE32: case STORE8: case FILL: case MEMCOPY: return 3;
    case CALL: return o->args[i.k];
    default: return 2;
    }
}
static int terminal(Op op) { return op >= JMP && op <= RET; }
static int effect(Op op) {
    return terminal(op) || op == CALL || op == PUT || op == BOUNDS || op == CAN_INC ||
           (op >= LOAD8 && op <= STORE64) || (op >= STORE8 && op <= VLOAD);
}
static int edges(Ins t) { return t.op == JMP ? 1 : t.op == RET ? 0 : 2; }
static int dest(Ins t, int e) { return (t.k >> (8*e)) & 255; }
static Ins term(const Fn *f, int b) {
    const Block *r = &f->b[b]; return f->ins[r->id[r->n-1]];
}
static void mark(Plan *p, int id) {
    if (id < 1 || id > p->f->n) { p->out->error = 1; return; }
    if (p->mark[id]) return;
    p->mark[id] = 1;
    Ins i = p->f->ins[id];
    for (int j = 0; j < arity(i, p->out); j++) {
        int v = i.v[j];
        if (v < 1 || v > p->f->n) { p->out->error = 1; return; }
        ++p->use[v]; mark(p, v);
    }
}
/* Discover only functions called by reachable blocks. No dead helper gets a
   type, code body, function index or locals. */
static int reach(Plan *p, const Module *m, int k, Out *o) {
    if (k < 0 || k >= m->n) return 0;
    if (p[k].f) return 1;
    const Fn *f = p[k].f = &m->fn[k];
    p[k].out = o;
    if (f->nb < 1 || f->nb > NB || f->n < 1 || f->n >= NV) return 0;
    for (int id = 1; id <= f->n; ++id) {
        Ins i = f->ins[id];
        if ((unsigned)i.op > EQ32 || (o->wide && i.op >= MEMCOPY) || (i.op == CALL && i.k >= (unsigned)m->n) ||
            ((i.op == GET || i.op == PUT) && i.k >= FIELDS) || (i.op == LANE && i.k >= 4)) return 0;
        if (i.op == ARG) {
            if (i.k >= 3) return 0;
            if ((int)i.k >= o->args[k]) o->args[k] = (int)i.k + 1;
        }
    }
    unsigned todo = 1;
    while (todo) {
        int b = 0; while (!(todo & (1u << b))) ++b;
        todo &= ~(1u << b);
        if (p[k].live[b]) continue;
        p[k].live[b] = 1; ++o->stats.blocks;
        const Block *r = &f->b[b];
        if (r->n < 1 || r->n > f->n) return 0;
        for (int j = 0; j < r->n; ++j) {
            int id = r->id[j];
            if (id < 1 || id > f->n) return 0;
            Ins i = f->ins[id];
            if (terminal(i.op) != (j + 1 == r->n)) return 0;
            if (i.op == CALL && !reach(p, m, (int)i.k, o)) return 0;
        }
        Ins t = term(f, b);
        for (int e = 0; e < edges(t); ++e) {
            int d = dest(t, e);
            if (!d || d >= f->nb) return 0;
            todo |= 1u << d;
        }
    }
    return 1;
}
/* Natural loops occupy [header,last backedge]. A forward jump exits a block
   ending at its target. Enlarge overlapping block ranges until nested. */
static int structure(Plan *p) {
    const Fn *f = p->f;
    int tail[NB] = {0}, start[NB];
    for (int i = 0; i < f->nb; ++i) start[i] = i;
    for (int b = 0; b < f->nb; ++b) if (p->live[b]) {
        p->last = b;
        Ins t = term(f,b);
        for (int e = 0; e < edges(t); ++e) {
            int d = dest(t,e);
            if (p->np[d] < 2) p->pred[d][p->np[d]] = b;
            ++p->np[d];
            if (d <= b) tail[d] = b+1;
            else if (d > b+1 && b < start[d]) start[d] = b;
        }
    }
    for (int i = 0; i < f->nb; ++i) {
        if (tail[i]) p->scope[p->ns++] = (Scope){i,tail[i],1};
        if (start[i] < i) p->scope[p->ns++] = (Scope){start[i],i,0};
    }
    int changed;
    do {
        changed = 0;
        for (int a = 0; a < p->ns; ++a) for (int b = 0; b < p->ns; ++b) {
            Scope s = p->scope[a], *t = &p->scope[b];
            if (s.lo < t->lo && t->lo < s.hi && s.hi < t->hi) {
                if (t->loop) return 0;
                t->lo = s.lo; changed = 1;
            }
        }
    } while (changed);
    return 1;
}
static void value(Plan *p, int id);
static void address(Plan *p, Ins i, unsigned shift) {
    Out *o = p->out;
    int a = i.v[0], b = i.v[1];
    Ins x = p->f->ins[a], y = p->f->ins[b];
    if (y.op == LIT && !y.k) value(p, a);
    else {
        if (x.op != LIT || x.k) value(p, a);
        value(p, b);
        if (shift) { lit(o, shift, o->wide); emit(o, o->wide ? 0x86 : 0x74); }
        if (x.op != LIT || x.k) emit(o, o->wide ? 0x7c : 0x6a);
    }
    if (o->wide) emit(o, 0xa7);
}
static void memory(Plan *p, Ins i) {
    Out *o = p->out;
    int byte = i.op == LOAD8 || i.op == STORE8;
    int wide = i.op == LOAD64 || i.op == STORE64;
    int store = i.op == STORE8 || i.op == STORE32 || i.op == STORE64;
    int shift = i.op == VLOAD || byte ? 0 : wide ? 3 : 2;
    if (!o->wide && wide) { o->error = 1; return; }
    Ins index = p->f->ins[i.v[1]];
    if (i.k > UINT32_MAX) { o->error = 1; return; }
    if (!o->wide && index.op == LIT && index.k <= ((UINT32_MAX-i.k) >> shift)) {
        /* A valid in-bounds constant element offset fits directly in memarg. */
        value(p, i.v[0]); i.k += index.k << shift;
    } else address(p, i, shift);
    if (store) value(p, i.v[2]);
    if (i.op == VLOAD) pair(o, 0xfd, 0);
    else if (store) emit(o, byte ? (o->wide ? 0x3c : 0x3a) : wide ? 0x37 : o->wide ? 0x3e : 0x36);
    else emit(o, byte ? (o->wide ? 0x31 : 0x2d) : wide ? 0x29 : o->wide ? 0x35 : 0x28);
    pair(o, i.op == VLOAD ? 4 : shift, i.k);
}
static void operation(Plan *p, Ins i) {
    Out *o = p->out;
    if ((i.op >= LOAD8 && i.op <= STORE64) || i.op == STORE8 || i.op == STORE32 || i.op == VLOAD) {
        memory(p, i); return;
    }
    int narrow = (i.op == ADD32 || i.op == ROR32) && o->wide;
    for (int j = 0; j < arity(i, o); ++j) {
        value(p, i.v[j]); if (narrow) emit(o, 0xa7);
    }
    switch (i.op) {
    case LIT: lit(o, i.k, o->wide); break;
    case COPY: break;
    case ADD: emit(o, o->wide ? 0x7c : 0x6a); break;
    case SUB: emit(o, o->wide ? 0x7d : 0x6b); break;
    case MUL: emit(o, o->wide ? 0x7e : 0x6c); break;
    case XOR: emit(o, o->wide ? 0x85 : 0x73); break;
    case OR: emit(o, o->wide ? 0x84 : 0x72); break;
    case AND: emit(o, o->wide ? 0x83 : 0x71); break;
    case SHL: lit(o, i.k, o->wide); emit(o, o->wide ? 0x86 : 0x74); break;
    case SHR: lit(o, i.k, o->wide); emit(o, o->wide ? 0x88 : 0x76); break;
    case ADD32: emit(o, 0x6a); break;
    case ROR32: lit(o, i.k, 0); emit(o, 0x78); break;
    case GET: get(o, p->field[i.k]); break;
    case PUT: set(o, p->field[i.k]); break;
    case CALL: pair(o, 0x10, o->index[i.k]); break;
    case BOUNDS: case CAN_INC:
        if (i.op == CAN_INC) { lit(o, UINT64_MAX, o->wide); emit(o, o->wide ? 0x51 : 0x46); }
        else emit(o, o->wide ? 0x5a : 0x4f);
        pair(o, 4, 0x40); emit(o, 0); emit(o, 11); break;
    case EQ32: emit(o, 0x46); break;
    case POPCNT: emit(o, o->wide ? 0x7b : 0x69); break;
    case MEMCOPY: pair(o, 0xfc, 10); emit(o, 0); emit(o, 0); break;
    case FILL: pair(o, 0xfc, 11); emit(o, 0); break;
    case SPLAT8: pair(o, 0xfd, 15); break;
    case SPLAT32: pair(o, 0xfd, 17); break;
    case VEQ8: pair(o, 0xfd, 35); break;
    case MASK8: pair(o, 0xfd, 100); break;
    case VADD: pair(o, 0xfd, 174); break;
    case VMUL: pair(o, 0xfd, 181); break;
    case LANE: pair(o, 0xfd, 27); emit(o, i.k); break;
    default: o->error = 1; break;
    }
    if (narrow) emit(o, 0xad);
}
static void value(Plan *p, int id) {
    if (p->out->error) return;
    if (p->local[id] >= 0) get(p->out, p->local[id]);
    else {
        if (p->busy[id]) { p->out->error = 1; return; }
        p->busy[id] = 1;
        operation(p, p->f->ins[id]);
        p->busy[id] = 0;
    }
}
/* Push all old operands before writing any new PHI. Backedges may exchange
   locals or rotate multiple loop-carried values in one parallel assignment. */
static int copies(Plan *p, int from, int to, int write) {
    const Block *r = &p->f->b[to];
    int count = 0, edge = p->pred[to][1] == from;
    for (int j = 0; j < r->n; ++j) {
        int id = r->id[j]; Ins i = p->f->ins[id];
        if (i.op != PHI) break;
        if (!p->mark[id] || i.v[edge] == id) continue;
        ++count;
        if (write) value(p, i.v[edge]);
    }
    if (write && count) for (int j = r->n; j-- > 0;) {
        int id = r->id[j]; Ins i = p->f->ins[id];
        if (i.op == PHI && p->mark[id] && i.v[edge] != id) set(p->out, p->local[id]);
    }
    return count;
}
static void jump(Plan *p, int b, int d, int cond, int extra) {
    if (d == b+1 && !cond) return;
    for (int j = p->nesting; j-- > 0;) {
        Scope s = p->stack[j];
        if (s.loop ? (d <= b && d == s.lo) : (d > b && d == s.hi)) {
            pair(p->out, cond ? 13 : 12, p->nesting - 1 - j + extra); return;
        }
    }
    p->out->error = 1;
}
static void transfer(Plan *p, int b, Ins t) {
    Out *o = p->out;
    if (t.op == RET) {
        value(p, t.v[0]);
        if (b != p->last || p->nesting) emit(o, 15);
        return;
    }
    int a = dest(t, 0), d = dest(t, 1);
    if (t.op != JMP) {
        int invert = a == b+1;
        if (invert) { int tmp = a; a = d; d = tmp; }
        value(p, t.v[0]);
        if (t.op == BEQ && p->f->ins[t.v[1]].op == LIT && !p->f->ins[t.v[1]].k) {
            if (!invert || o->wide) emit(o, o->wide ? 0x50 : 0x45);
            if (invert && o->wide) emit(o, 0x45);
        } else {
            value(p, t.v[1]);
            if (t.op == BEQ) emit(o, (o->wide ? 0x51 : 0x46) + invert);
            else emit(o, (o->wide ? 0x54 : 0x49) + 6*invert);
        }
        if (copies(p, b, a, 0)) {
            pair(o, 4, 0x40); copies(p, b, a, 1); jump(p, b, a, 0, 1); emit(o, 11);
        } else jump(p, b, a, 1, 0);
        a = d;
    }
    copies(p, b, a, 1); jump(p, b, a, 0, 0);
}
static void body(Plan *p, int k) {
    Out *o = p->out;
    const Fn *f = p->f;
    if (!structure(p)) { o->error = 1; return; }
    for (int b = 0; b < f->nb; ++b) if (p->live[b]) {
        const Block *r = &f->b[b];
        for (int j = 0; j < r->n; ++j) {
            int id = r->id[j]; Ins i = f->ins[id];
            if (i.op == PHI && p->np[b] != 2) { o->error = 1; return; }
            if (effect(i.op)) mark(p, id);
        }
    }
    if (o->error) return;
    for (int j = 0; j < f->n; ++j) {
        int changed = 0;
        for (int id = 1; id <= f->n; ++id) if (p->mark[id] && !p->vector[id]) {
            Ins i = f->ins[id];
            if ((i.op >= VLOAD && i.op <= VMUL && i.op != MASK8) ||
                ((i.op == PHI || i.op == COPY) && p->vector[i.v[0]])) {
                p->vector[id] = 1; changed = 1;
            }
        }
        if (!changed) break;
    }
    int n = o->args[k], vectors = 0;
    for (int i = 0; i < FIELDS; ++i) p->field[i] = -1;
    for (int id = 1; id <= f->n; ++id) {
        Ins i = f->ins[id]; p->local[id] = -1;
        if (!p->mark[id]) { ++o->stats.dead; continue; }
        if (i.op == ARG) { p->local[id] = i.k; continue; }
        if (i.op == PHI) ++o->stats.phis;
        if ((i.op == GET || i.op == PUT) && p->field[i.k] < 0) p->field[i.k] = n++;
        if (i.op == PHI || (p->use[id] && (i.op == GET || effect(i.op) ||
            (p->use[id] > 1 && i.op != LIT)))) {
            p->local[id] = p->vector[id] ? vectors++ : n++;
        } else if (p->use[id]) ++o->stats.stacked;
    }
    for (int id = 1; id <= f->n; ++id)
        if (p->vector[id] && p->local[id] >= 0) p->local[id] += n;
    size_t start = begin(o, 0);
    emit(o, (n != o->args[k]) + !!vectors);
    if (n != o->args[k]) { uleb(o, n - o->args[k]); emit(o, o->wide ? 0x7e : 0x7f); }
    if (vectors) { uleb(o, vectors); emit(o, 0x7b); }
    for (int b = 0; b <= f->nb; ++b) {
        while (p->nesting && p->stack[p->nesting-1].hi == b) { emit(o, 11); --p->nesting; }
        if (b == f->nb || !p->live[b]) continue;
        for (int end = f->nb; end > b; --end) for (int j = 0; j < p->ns; ++j) {
            Scope s = p->scope[j];
            if (s.lo != b || s.hi != end) continue;
            p->stack[p->nesting++] = s;
            pair(o, 2 + s.loop, 0x40); o->stats.loops += s.loop;
        }
        const Block *r = &f->b[b];
        for (int j = 0; j < r->n-1; ++j) {
            int id = r->id[j]; Ins i = f->ins[id];
            if (!p->mark[id] || i.op == ARG || i.op == PHI) continue;
            if (p->local[id] < 0 && !effect(i.op)) continue;
            operation(p, i);
            if (p->local[id] >= 0) set(o, p->local[id]);
            else if (i.op == CALL || i.op == VLOAD || (i.op >= LOAD8 && i.op <= LOAD64)) emit(o, 26);
        }
        transfer(p, b, term(f, b));
    }
    if (p->nesting) o->error = 1;
    if (term(f,p->last).op != RET) emit(o, 0);
    emit(o, 11); finish(o, start);
}
size_t wasm_compile(const Module *m, WasmOptions opt, uint8_t *buf, size_t cap, WasmStats *stats) {
    if (!m || m->n < 1 || m->n > NF || !buf || !opt.name || !strcmp(opt.name,"memory") ||
        (opt.bytes && !opt.data) || opt.bytes > 131072) return 0;
    Plan p[NF] = {0};
    Out o = {.p = buf, .cap = cap, .wide = !!opt.word64};
    if (!reach(p, m, 0, &o)) return 0;
    int types[4] = {-1,-1,-1,-1}, nt = 0;
    for (int k = 0; k < m->n; ++k) if (p[k].f) {
        o.index[k] = o.stats.functions++;
        int a = o.args[k];
        if (types[a] < 0) types[a] = nt++;
        o.type[k] = types[a];
    }
    static const uint8_t header[] = {0,97,115,109,1,0,0,0};
    for (unsigned i = 0; i < sizeof header; ++i) emit(&o, header[i]);
    size_t s = begin(&o, 1); uleb(&o, nt);
    for (int t = 0; t < nt; ++t) for (int a = 0; a < 4; ++a) if (types[a] == t) {
        pair(&o, 0x60, a);
        for (int j = 0; j < a; ++j) emit(&o, o.wide ? 0x7e : 0x7f);
        pair(&o, 1, o.wide ? 0x7e : 0x7f);
    }
    finish(&o, s);
    s = begin(&o, 3); uleb(&o, o.stats.functions);
    for (int k = 0; k < m->n; ++k) if (p[k].f) uleb(&o, o.type[k]);
    finish(&o, s);
    s = begin(&o, 5); emit(&o, 1); pair(&o, 0, 2); finish(&o, s);
    s = begin(&o, 7); emit(&o, 2);
    name(&o, "memory"); pair(&o, 2, 0); name(&o, opt.name); pair(&o, 0, 0); finish(&o, s);
    s = begin(&o, 10); uleb(&o, o.stats.functions);
    for (int k = 0; k < m->n; ++k) if (p[k].f) body(&p[k], k);
    finish(&o, s);
    if (opt.bytes) {
        s = begin(&o, 11); pair(&o, 1, 0); lit(&o, 0, 0); emit(&o, 11); uleb(&o, opt.bytes);
        for (unsigned i = 0; i < opt.bytes; ++i) emit(&o, opt.data[i]);
        finish(&o, s);
    }
    if (stats) *stats = o.stats;
    return o.error ? 0 : o.n;
}
