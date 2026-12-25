#include "vcgen.h"
#include <string.h>

static bool ref_ok(Ref r, int locals, bool args, bool post) {
    return r.reg == LITERAL || r.reg == X || r.reg == N ||
           (args && (r.reg == P || r.reg == Q)) || (post && r.reg == RESULT) ||
           (r.reg >= LOCAL && r.reg < LOCAL + locals);
}

static bool preds_ok(const Pred *ps, int size, int locals, bool args, bool post) {
    for (int i = 0; i < size; i++) {
        Pred p = ps[i];
        if (p.rel == END) continue;
        if ((i && !ps[i-1].rel) || p.rel < EQ || p.rel > GT ||
            !ref_ok(p.a, locals, args, post) || !ref_ok(p.b, locals, args, post))
            return false;
    }
    return true;
}

static bool header(const Block *b) { return b->invariant[0].rel != END; }

static bool valid(const Function *f) {
    if (f->count < 1 || f->count > BLOCKS ||
        !preds_ok(f->requires, CLAUSES, 0, false, false) ||
        !preds_ok(f->ensures, CLAUSES, 0, false, true)) return false;
    for (int i = 0; i < f->count; i++) {
        const Block *b = &f->block[i];
        if (!preds_ok(b->invariant, CLAUSES, 0, true, false)) return false;
        if (header(b) && (!i || !ref_ok(b->high, 0, true, false) ||
                          !ref_ok(b->low, 0, true, false))) return false;
        int pc = 0;
        for (int j = 0; j < INSTS; j++) {
            Inst s = b->code[j];
            if (s.op == END) continue;
            if (j != pc || s.op < ADD || s.op > SLICE ||
                !ref_ok(s.a, pc, i, false) ||
                (s.op != LOAD && !ref_ok(s.b, pc, i, false))) return false;
            pc++;
        }
        if (!preds_ok(&b->branch, 1, pc, i, false)) return false;
        for (int j = 0; j <= (b->branch.rel != END); j++) {
            Edge e = j ? b->no : b->yes;
            if (!ref_ok(e.p, pc, i, false)) return false;
            if (e.to == RET) continue;
            if (e.to < 0 || e.to >= f->count || !ref_ok(e.q, pc, i, false) ||
                (e.to <= i && !header(&f->block[e.to]))) return false;
        }
    }
    return true;
}

/* Hash-cons all terms. Id 0 is reserved for exhaustion, which poisons
 * the entire plan. There are twice as many cache slots as terms. */
static Id node(Plan *p, Op op, Id a, Id b) {
    unsigned key = (op * 73u + (unsigned)a * 337u + (unsigned)b) % CACHE;
    while (p->cache[key]) {
        Id old = p->cache[key];
        Term t = p->term[old];
        if (t.op == op && t.a == a && t.b == b) return old;
        key = (key + 1) % CACHE;
    }
    if (p->terms == TERMS) return 0;
    Id id = p->terms++;
    p->term[id] = (Term){op, a, b};
    return p->cache[key] = id;
}

static Id lit(Plan *p, int32_t n) { return node(p, CONST, n, 0); }
static Id both(Plan *p, Id a, Id b) {
    if (a == b) return a;
    return node(p, AND, a, b);
}
static Id range(Plan *p, Id x) {
    Id lo = node(p, LE, lit(p, INT32_MIN), x);
    Id hi = node(p, LE, x, lit(p, INT32_MAX));
    return both(p, lo, hi);
}

typedef struct {
    Id reg[LOCAL + INSTS], path, rank;
    int cut;
    Site site;
} State;

static Id read_ref(Plan *p, const State *s, Ref a) {
    return a.reg == LITERAL ? lit(p, a.imm) : s->reg[a.reg];
}

static Id predicate(Plan *p, const State *s, Pred test) {
    Id a = read_ref(p, s, test.a), b = read_ref(p, s, test.b);
    if (test.offset) b = node(p, ADD, b, lit(p, test.offset));
    return node(p, test.rel, a, b);
}

static Id rank(Plan *p, const State *s, const Block *b) {
    Id hi = read_ref(p, s, b->high), lo = read_ref(p, s, b->low);
    return node(p, SUB, hi, lo);
}

static bool syntactic(const Plan *p, Id path, Id goal) {
    if (!path || !goal) return false;
    Term g = p->term[goal];
    if (g.a == g.b && (g.op == EQ || g.op == LE || g.op == GE)) return true;
    while (path && p->term[path].op == AND) {
        if (p->term[path].b == goal) return true;
        path = p->term[path].a;
    }
    return path == goal;
}

/* Each check is available only to later operations, never to itself. */
static void require(Plan *p, State *s, Kind kind, Id goal) {
    if (p->count == GOALS) return;
    s->site.kind = kind;
    bool trivial = syntactic(p, s->path, goal);
    p->vc[p->count++] = (VC){s->site, s->path, goal, trivial};
    if (!trivial) s->path = both(p, s->path, goal);
}

static void clauses(Plan *p, State *s, const Pred *ps, Kind kind, bool assume) {
    for (int i = 0; i < CLAUSES && ps[i].rel; i++) {
        Id test = predicate(p, s, ps[i]);
        if (assume) s->path = both(p, s->path, test);
        else {
            s->site.clause = i;
            require(p, s, kind, test);
        }
    }
    s->site.clause = 0;
}

static Id instruction(Plan *p, State *s, Inst ins) {
    Id a = read_ref(p, s, ins.a), zero = lit(p, 0);
    Id n = s->reg[N];
    if (ins.op == LOAD) {
        Id lo = node(p, LE, zero, a), hi = node(p, LT, a, n);
        require(p, s, INDEX, both(p, lo, hi));
        return node(p, LOAD, a, 0);
    }
    Id b = read_ref(p, s, ins.b);
    if (ins.op == SLICE) {
        Id lo = node(p, LE, zero, a), ordered = node(p, LE, a, b);
        Id hi = node(p, LE, b, n);
        require(p, s, WINDOW, both(p, both(p, lo, ordered), hi));
        return node(p, SUB, b, a);
    }
    if (ins.op == DIV || ins.op == REM)
        require(p, s, NONZERO, node(p, NE, b, zero));
    if (ins.op == SHL || ins.op == SHR) {
        Id lo = node(p, LE, zero, b), hi = node(p, LT, b, lit(p, 32));
        require(p, s, SHIFT, both(p, lo, hi));
    }
    Id r = node(p, ins.op, a, b);
    /* Remainder also needs the quotient to fit (checked divmod). */
    if (ins.op != SHR)
        require(p, s, RANGE, range(p, ins.op == REM ? node(p, DIV, a, b) : r));
    return r;
}

/* Explore one acyclic segment. Cut edges prove establishment or preservation;
 * the second pass below re-enters each header with universally fresh p,q. */
static bool walk(const Function *f, Plan *p, int i, State s) {
    if (++p->visits > TERMS || p->terms == TERMS || p->count == GOALS) return false;
    const Block *b = &f->block[i];
    s.site = (Site){.block = i};
    for (int j = 0; j < INSTS && b->code[j].op; j++) {
        s.reg[LOCAL + j] = instruction(p, &s, b->code[j]);
        s.site.pc++;
    }
    for (int j = 0; j <= (b->branch.rel != END); j++) {
        State t = s;
        Edge e = j ? b->no : b->yes;
        if (b->branch.rel) {
            Pred test = b->branch;
            /* Comparison enum pairs are logical complements. */
            if (j) test.rel = EQ + ((test.rel - EQ) ^ 1);
            t.path = both(p, t.path, predicate(p, &s, test));
        }
        if (e.to == RET) {
            t.reg[RESULT] = read_ref(p, &s, e.p);
            clauses(p, &t, f->ensures, POST, false);
            continue;
        }
        t.reg[P] = read_ref(p, &s, e.p);
        t.reg[Q] = read_ref(p, &s, e.q);
        const Block *dest = &f->block[e.to];
        if (header(dest)) {
            if (e.to < s.cut) return false; /* multiple headers in a cycle */
            bool back = e.to == s.cut;
            clauses(p, &t, dest->invariant, back ? PRESERVE : INIT, false);
            if (back) require(p, &t, DECREASE, node(p, LT, rank(p, &t, dest), s.rank));
        } else if (!walk(f, p, e.to, t)) return false;
    }
    return p->terms < TERMS && p->count < GOALS;
}

bool generate(const Function *f, Plan *p) {
    p->count = p->terms = p->visits = 0;
    if (!valid(f)) return false;
    memset(p->cache, 0, sizeof(p->cache));
    p->terms = 1;
    State start = {0};
    start.reg[X] = node(p, VAR, X, 0);
    start.reg[N] = node(p, VAR, N, 0);
    start.path = node(p, LE, lit(p, 0), start.reg[N]);
    clauses(p, &start, f->requires, INIT, true);
    for (int i = 0; i < f->count; i++) {
        const Block *b = &f->block[i];
        State s = start;
        if (i) {
            if (!header(b)) continue;
            s.cut = s.site.block = i;
            s.reg[P] = node(p, VAR, P, 0);
            s.reg[Q] = node(p, VAR, Q, 0);
            clauses(p, &s, b->invariant, INIT, true);
            s.rank = rank(p, &s, b);
            require(p, &s, NONNEG, node(p, LE, lit(p, 0), s.rank));
        }
        if (!walk(f, p, i, s)) {
            p->count = p->terms = 0;
            return false;
        }
    }
    return true;
}

const char *kind_name(Kind k) {
    static const char *const names[] = {
        "i32-range", "nonzero", "shift", "index", "window", "init",
        "preserve", "nonnegative", "decrease", "post"
    };
    return names[k];
}

void dump(FILE *out, const Plan *p) {
    static const char *const names[] = {
        "", "+", "-", "*", "div", "rem", "shl", "shr", "load", "slice",
        "==", "!=", "<", ">=", "<=", ">", "&&"
    };
    /* Only print terms reachable from the residual proof obligations. */
    bool used[TERMS] = {0};
    int simple = 0;
    for (int i = 0; i < p->count; i++) {
        VC v = p->vc[i];
        if (v.syntactic) simple++;
        else used[v.path] = used[v.goal] = true;
    }
    for (int i = p->terms - 1; i > 0; i--) {
        Term t = p->term[i];
        if (used[i] && t.op != CONST && t.op != VAR) used[t.a] = used[t.b] = true;
    }
    fprintf(out, "%d obligations (%d syntactic)\n", p->count, simple);
    fputs("forall x,n,p,q:i32 buffer:i32->i32\n", out);
    for (int i = 1; i < p->terms; i++) {
        if (!used[i]) continue;
        Term t = p->term[i];
        fprintf(out, "t%d = ", i);
        if (t.op == CONST) fprintf(out, "%d\n", t.a);
        else if (t.op == VAR) fprintf(out, "%c\n", "xnpq"[t.a - X]);
        else if (t.op == LOAD) fprintf(out, "buffer[t%d]\n", t.a);
        else fprintf(out, "t%d %s t%d\n", t.a, names[t.op], t.b);
    }
    for (int i = 0; i < p->count; i++) {
        VC v = p->vc[i];
        if (v.syntactic) continue;
        fprintf(out, "vc%d b%d.%d %s[%d]: t%d => t%d\n", i, v.site.block,
                v.site.pc, kind_name(v.site.kind), v.site.clause, v.path, v.goal);
    }
}
