#include "vcgen.h"

/* Untrusted interval pass: prioritize likely failures and reach narrow
 * branches. No result here removes or discharges a verification condition. */
typedef struct { int64_t lo, hi; } Interval;
static const Interval i32 = {INT32_MIN, INT32_MAX};
static int64_t min(int64_t a, int64_t b) { return a < b ? a : b; }
static int64_t max(int64_t a, int64_t b) { return a > b ? a : b; }

static Interval meet(Interval a, Interval b) {
    return (Interval){max(a.lo, b.lo), min(a.hi, b.hi)};
}

/* For a comparison a rel b, project the satisfying region onto both axes. */
static void restrict_pair(Op rel, Interval *a, Interval *b) {
    if (rel == GE || rel == GT) {
        restrict_pair(rel == GE ? LE : LT, b, a);
    } else if (rel == LE || rel == LT) {
        a->hi = min(a->hi, b->hi - (rel == LT));
        b->lo = max(b->lo, a->lo + (rel == LT));
    } else if (rel == EQ) {
        Interval both = meet(*a, *b);
        *a = *b = both;
    }
}

static Interval atom(Term t, const Interval *var) {
    return t.op == VAR ? var[t.a] : (Interval){t.a, t.a};
}

static void narrow(const Plan *p, Id id, Interval *var) {
    Term t = p->term[id];
    if (t.op == AND) {
        narrow(p, t.a, var);
        narrow(p, t.b, var);
        return;
    }
    Term left = p->term[t.a], right = p->term[t.b];
    if ((left.op != CONST && left.op != VAR) ||
        (right.op != CONST && right.op != VAR)) return;
    Interval a = atom(left, var), b = atom(right, var);
    restrict_pair(t.op, &a, &b);
    if (left.op == VAR) var[left.a] = meet(var[left.a], a);
    if (right.op == VAR) var[right.a] = meet(var[right.a], b);
}

static Interval transfer(Op op, Interval a, Interval b) {
    /* Operands of arithmetic nodes are checked i32 on the active path.
     * Use wider results until after the corresponding range check. */
    if (op >= ADD && op <= SHR) {
        a = meet(a, i32);
        b = meet(b, i32);
        if (a.lo > a.hi || b.lo > b.hi) return i32;
    }
    switch (op) {
    case ADD: return (Interval){a.lo + b.lo, a.hi + b.hi};
    case SUB: return (Interval){a.lo - b.hi, a.hi - b.lo};
    case MUL: {
        int64_t u = a.lo*b.lo, v = a.lo*b.hi, w = a.hi*b.lo, z = a.hi*b.hi;
        return (Interval){min(min(u,v),min(w,z)), max(max(u,v),max(w,z))};
    }
    case DIV:
        if (a.lo > INT32_MIN || b.lo > -1 || b.hi < -1) return i32;
        return (Interval){INT32_MIN, -(int64_t)INT32_MIN};
    case SHL: {
        b = meet(b, (Interval){0, 31});
        if (b.lo > b.hi) return i32;
        int64_t lo = INT64_C(1) << b.lo, hi = INT64_C(1) << b.hi;
        return (Interval){a.lo * (a.lo < 0 ? hi : lo), a.hi * (a.hi < 0 ? lo : hi)};
    }
    case EQ: return (Interval){a.lo == b.hi && a.hi == b.lo, 1};
    case NE: return (Interval){a.hi < b.lo || b.hi < a.lo, 1};
    case LT: return (Interval){a.hi < b.lo, 1};
    case LE: return (Interval){a.hi <= b.lo, 1};
    case GE: return (Interval){a.lo >= b.hi, 1};
    case GT: return (Interval){a.lo > b.hi, 1};
    case AND: return (Interval){a.lo && b.lo, 1};
    default: return i32;
    }
}

static bool uncertain(const Plan *p, VC v, Interval *var) {
    for (int j = X; j <= Q; j++) var[j] = i32;
    narrow(p, v.path, var);
    narrow(p, v.path, var);
    for (int j = X; j <= Q; j++) if (var[j].lo > var[j].hi) return false;
    Interval bounds[TERMS];
    bounds[0] = i32;
    for (int i = 1; i <= v.goal; i++) {
        Term t = p->term[i];
        if (t.op == CONST || t.op == VAR) bounds[i] = atom(t, var);
        else bounds[i] = transfer(t.op, bounds[t.a], bounds[t.b]);
    }
    return !bounds[v.goal].lo;
}

static bool attempt(const Function *f, Feedback *out, Input in) {
    out->tried++;
    Outcome result = replay(f, in, 256, &out->witness);
    out->ran += result != EXCLUDED;
    out->exhausted += result == FUEL;
    return result == VIOLATION;
}

static uint32_t random_word(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static int32_t sample(uint32_t *s, Interval r) {
    return (int32_t)(r.lo + random_word(s) % (r.hi - r.lo + 1));
}

bool find_bug(const Function *f, const Plan *p, uint32_t seed, Feedback *out) {
    *out = (Feedback){0};
    if (!seed) seed = 1;
    Interval vars[Q + 1];
    /* Try narrowed path endpoints before the generic boundary corpus. */
    for (int i = 0; i < p->count; i++) {
        if (!uncertain(p, p->vc[i], vars)) continue;
        out->uncertain++;
        Interval x = vars[X], n = vars[N];
        Input probes[] = {
            {x.lo, n.lo, 0, 1}, {x.hi, n.lo, 1, 0}, {x.lo, n.hi, -1, 0},
            {x.hi, n.hi, INT32_MAX, INT32_MIN},
            {sample(&seed, x), sample(&seed, n), sample(&seed, i32), sample(&seed, i32)}
        };
        for (unsigned j = 0; j < sizeof probes / sizeof *probes; j++)
            if (attempt(f, out, probes[j])) return true;
    }
    static const int32_t lens[] = {0, 1, 2, 31, 32, INT32_MAX};
    for (unsigned i = 0; i < sizeof lens / sizeof *lens; i++) {
        int32_t n = lens[i];
        int32_t values[] = {0, 1, -1, INT32_MIN, INT32_MAX, n-1, n, 31, 32};
        for (unsigned j = 0; j < sizeof values / sizeof *values; j++) {
            int32_t x = values[j];
            if (attempt(f, out, (Input){x, n, x, n-1})) return true;
        }
    }
    for (int i = 0; i < 64; i++) {
        int32_t n = random_word(&seed) & (i % 2 ? 63 : INT32_MAX);
        int32_t x = i % 3 ? sample(&seed, i32) : sample(&seed, (Interval){0, n});
        if (attempt(f, out, (Input){x, n, sample(&seed, i32), sample(&seed, i32)}))
            return true;
    }
    return false;
}
