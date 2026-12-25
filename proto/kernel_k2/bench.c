/* Untrusted proof assembler. Every proof below has to pass the byte
 * reader; there is no in-process theorem constructor in the kernel API. */
#include "k2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef k2_id Id;
enum { B = K_BOOL, I = K_IND, WIDTH = 64 };
static struct k2_arena scratch;
static uint8_t stream[K_CAP * 7];
static size_t n, ns;
static unsigned slots;
static struct term { Id op, a, b, type; } term[K_CAP];
static Id cache[K_CAP], proof_cache[K_CAP], next[K_CAP];
static struct rule { Id op, a, b, c; } rule[K_CAP];

static void require(int valid, const char *label) {
    if (!valid) {
        fprintf(stderr, "failed %s at slot %u, step %u, nodes %u, fuel %u\n",
                label, scratch.used, scratch.steps, scratch.count, scratch.fuel);
        exit(1);
    }
}

static void reset(void) {
    memset(cache, 0, sizeof(cache));
    memset(proof_cache, 0, sizeof(proof_cache));
    n = ns = 0;
    slots = 3;
}

static Id emit(Id op, Id a, Id b, Id c) {
    static const char format[][4] = K2_FORMATS;
    Id args[] = {a, b, c};
    require(slots < K_CAP, "assembler capacity");
    if (op >= K_UNFOLD) {
        Id key = (Id)(op * 239u + a * 65521u + b * 9973u + c);
        for (Id i = proof_cache[key]; i; i = next[i]) {
            struct rule prev = rule[i];
            if (prev.op == op && prev.a == a && prev.b == b && prev.c == c) return i;
        }
        next[slots] = proof_cache[key];
        proof_cache[key] = slots;
        rule[slots] = (struct rule){op, a, b, c};
    }
    stream[n++] = op;
    for (unsigned i = 0; format[op][i]; ++i) {
        stream[n++] = args[i];
        stream[n++] = args[i] >> 8;
    }
    return slots++;
}

static Id make(Id op, Id a, Id b, Id type) {
    Id key = (Id)((op * 8191u + a) * 257u + b);
    for (Id i = cache[key]; i; i = next[i])
        if (term[i].op == op && term[i].a == a && term[i].b == b) return i;
    Id i = emit(op, a, b, 0);
    next[i] = cache[key];
    term[i] = (struct term){op, a, b, type};
    return cache[key] = i;
}

static Id arrow(Id a, Id b) { return make(K_ARROW, a, b, 0); }
static Id var(Id name, Id type) { return make(K_VAR, name, type, type); }
static Id app(Id a, Id b) { return make(K_APP, a, b, term[term[a].type].b); }
static Id ap2(Id f, Id a, Id b) { return app(app(f, a), b); }
static Id ap3(Id f, Id a, Id b, Id c) { return app(ap2(f, a, b), c); }
static Id lam(Id a, Id b) { return make(K_LAM, a, b, arrow(term[a].type, term[b].type)); }
static Id eqc(Id ty) { return make(K_EQC, ty, 0, arrow(ty, arrow(ty, B))); }
static Id eq(Id a, Id b) { return ap2(eqc(term[a].type), a, b); }
static Id def(Id t) { return make(K_DEF, t, 0, term[t].type); }
static void goal(Id t) { emit(K_GOAL, t, 0, 0); ns = n; }
static Id refl(Id a) { return emit(K_REFL, a, 0, 0); }
static Id trans(Id a, Id b) { return emit(K_TRANS, a, b, 0); }
static Id comb(Id a, Id b) { return emit(K_MK_COMB, a, b, 0); }
static Id lift(Id x, Id th) { return emit(K_ABS, x, th, 0); }
static Id beta(Id a) { return emit(K_BETA, a, 0, 0); }
static Id assume(Id a) { return emit(K_ASSUME, a, 0, 0); }
static Id rewrite(Id e, Id th) { return emit(K_EQ_MP, e, th, 0); }
static Id ded(Id a, Id b) { return emit(K_DEDUCT_ANTISYM, a, b, 0); }
static Id inst(Id th, Id v, Id r) { return emit(K_INST, th, v, r); }
static Id sym(Id lhs, Id th) {
    return rewrite(comb(comb(refl(eqc(term[lhs].type)), th), refl(lhs)), refl(lhs));
}

/* The generator uses disjoint fresh names in all beta-redexes here.
 * The verifier independently performs capture-avoiding substitution. */
static Id replace(Id t, Id from, Id to) {
    if (t == from) return to;
    struct term x = term[t];
    if (x.op == K_APP) return app(replace(x.a, from, to), replace(x.b, from, to));
    if (x.op == K_LAM && x.a != from) return lam(x.a, replace(x.b, from, to));
    return t;
}

static Id reduce(Id f, unsigned len, const Id *args) {
    Id th = term[f].op == K_DEF ? emit(K_UNFOLD, f, 0, 0) : refl(f);
    if (term[f].op == K_DEF) f = term[f].a;
    for (unsigned i = 0; i < len; ++i) {
        require(term[f].op == K_LAM, "expected lambda");
        th = trans(comb(th, refl(args[i])), beta(app(f, args[i])));
        if (i + 1 < len) f = replace(term[f].b, term[f].a, args[i]);
    }
    return th;
}

static Id red2(Id f, Id a, Id b) { return reduce(f, 2, (Id[]){a, b}); }
static Id red3(Id f, Id a, Id b, Id c) { return reduce(f, 3, (Id[]){a, b, c}); }

/* HOL logical connectives are ordinary terms, not checker opcodes.
 * T := (id = id), forall x.P := (lambda x.P) = (lambda x.T).
 * p AND q := (lambda f.f p q) = (lambda f.f T T).
 * p IMP q := (p AND q) = p. */
static Id identity, truth, falsity, bin, and_fn;
static Id all(Id x, Id p) { return eq(lam(x, p), lam(x, truth)); }
static Id both(Id a, Id b) { return ap2(and_fn, a, b); }
static Id imp(Id a, Id b) { return eq(both(a, b), a); }
static Id tr(void) { return refl(identity); }
static Id from_true(Id p, Id p_eq_t) { return rewrite(sym(p, p_eq_t), tr()); }
static Id generalize(Id x, Id th) { return lift(x, ded(th, tr())); }

static void logic(void) {
    reset();
    Id x = var(500, B), y = var(501, B);
    identity = lam(x, x);
    truth = eq(identity, identity);
    falsity = all(x, x);
    bin = var(502, arrow(B, arrow(B, B)));
    and_fn = def(lam(x, lam(y, eq(lam(bin, ap2(bin, x, y)), lam(bin, ap2(bin, truth, truth))))));
}

/* Specialize an equality between abstractions, reducing both sides. */
static Id at(Id f, Id g, Id th, Id v) {
    return trans(sym(app(f, v), beta(app(f, v))), trans(comb(th, refl(v)), beta(app(g, v))));
}

static Id specialize(Id x, Id p, Id th, Id v, Id result) {
    return from_true(result, at(lam(x, p), lam(x, truth), th, v));
}

static Id intro(Id a, Id b, Id pa, Id pb) {
    Id th = lift(bin, comb(comb(refl(bin), ded(pa, tr())), ded(pb, tr())));
    return rewrite(sym(both(a, b), red2(and_fn, a, b)), th);
}

static Id project(Id a, Id b, Id th, int right) {
    Id x = var(503, B), y = var(504, B), f = lam(x, lam(y, right ? y : x));
    Id unpack = rewrite(red2(and_fn, a, b), th);
    Id pair = at(lam(bin, ap2(bin, a, b)), lam(bin, ap2(bin, truth, truth)), unpack, f);
    return from_true(right ? b : a, trans(sym(ap2(f, a, b), red2(f, a, b)),
                                         trans(pair, red2(f, truth, truth))));
}

static Id discharge(Id a, Id b, Id pb) {
    return ded(intro(a, b, assume(a), pb), project(a, b, assume(both(a, b)), 0));
}
static Id mp(Id a, Id b, Id th, Id pa) {
    return project(a, b, rewrite(sym(both(a, b), th), pa), 1);
}

static void propositional(void) {
    logic();
    Id p = var(1, B), q = var(2, B);
    goal(imp(p, imp(q, both(p, q))));
    discharge(p, imp(q, both(p, q)), discharge(q, both(p, q), intro(p, q, assume(p), assume(q))));
}

static void predicate(void) {
    logic();
    Id alpha = make(K_TVAR, 1, 0, 0), x = var(1, alpha), y = var(2, alpha);
    Id p = var(3, arrow(alpha, B)), q = var(4, arrow(alpha, B));
    Id px = app(p, x), qx = app(q, x), py = app(p, y), qy = app(q, y);
    Id step = all(x, imp(px, qx)), base = all(x, px), conclusion = all(y, qy);
    goal(imp(step, imp(base, conclusion)));
    Id point = specialize(x, imp(px, qx), assume(step), y, imp(py, qy));
    Id at_y = specialize(x, px, assume(base), y, py);
    Id result = generalize(y, mp(py, qy, point, at_y));
    discharge(step, imp(base, conclusion), discharge(base, conclusion, result));
}

/* Induction on the least successor-closed predicate over Church numerals:
 * N n = forall P. (P 0 AND (forall m. P m -> P (S m))) -> P n.
 * Prove N n -> n f (f x) = f (n f x), i.e. n + 1 = 1 + n. */
static Id property(Id m, Id f, Id x) {
    return eq(ap2(m, f, app(f, x)), app(f, ap2(m, f, x)));
}
static Id induction_step(Id m, Id s, Id p) {
    return all(m, imp(app(p, m), app(p, app(s, m))));
}
static void induction(void) {
    logic();
    Id endo = arrow(I, I), nat = arrow(endo, endo);
    Id u = var(1, endo), v = var(2, I), k = var(3, nat);
    Id z = def(lam(u, lam(v, v)));
    Id s = def(lam(k, lam(u, lam(v, app(u, ap2(k, u, v))))));
    Id m = var(4, nat), j = var(5, nat), num = var(6, nat);
    Id f = var(7, endo), x = var(8, I), p = var(9, arrow(nat, B));
    Id clause = imp(both(app(p, z), induction_step(m, s, p)), app(p, num));
    Id natural = all(p, clause), prop = property(num, f, x);
    goal(imp(natural, prop));

    Id pred = lam(j, property(j, f, x)), fx = app(f, x);
    Id base = trans(red2(z, f, fx), sym(app(f, ap2(z, f, x)), comb(refl(f), red2(z, f, x))));
    Id pz = app(pred, z), pm = app(pred, m), ps = app(pred, app(s, m));
    Id base_case = rewrite(sym(pz, beta(pz)), base);
    Id ih = rewrite(beta(pm), assume(pm));
    Id rhs = app(f, ap3(s, m, f, x));
    Id next = trans(red3(s, m, f, fx), comb(refl(f), ih));
    next = trans(next, sym(rhs, comb(refl(f), red3(s, m, f, x))));
    Id step = generalize(m, discharge(pm, ps, rewrite(sym(ps, beta(ps)), next)));
    Id pn = app(pred, num), st = induction_step(m, s, pred), cases = both(pz, st);
    Id use = specialize(p, clause, assume(natural), pred, imp(cases, pn));
    Id pn_th = mp(cases, pn, use, intro(pz, st, base_case, step));
    discharge(natural, prop, rewrite(beta(pn), pn_th));
}

/* A concrete coefficient case of linear distributivity: 2*(m+n) =
 * 2*m + 2*n, evaluated at arbitrary f and x. Doubling a Church numeral
 * iterates f composed with itself; addition composes iterators. */
static void linear(void) {
    reset();
    Id endo = arrow(I, I), nat = arrow(endo, endo);
    Id u = var(1, endo), v = var(2, I), w = var(3, I);
    Id a = var(4, nat), b = var(5, nat), m = var(6, nat), num = var(7, nat);
    Id f = var(8, endo), x = var(9, I);
    Id add = def(lam(a, lam(b, lam(u, lam(v, ap2(a, u, ap2(b, u, v)))))));
    Id twice = def(lam(a, lam(u, lam(v, ap2(a, lam(w, app(u, app(u, w))), v)))));
    Id sum = ap2(add, m, num), dm = app(twice, m), dn = app(twice, num);
    Id rhs = ap2(ap2(add, dm, dn), f, x);
    goal(eq(ap3(twice, sum, f, x), rhs));
    Id ff = lam(w, app(f, app(f, w)));
    Id left = trans(red3(twice, sum, f, x), reduce(add, 4, (Id[]){m, num, ff, x}));
    Id right = reduce(add, 4, (Id[]){dm, dn, f, x});
    right = trans(right, red3(twice, m, f, ap2(dn, f, x)));
    right = trans(right, comb(refl(app(m, ff)), red3(twice, num, f, x)));
    trans(left, sym(rhs, right));
}

/* A word is lambda k. k b0 ... b63 with little-endian Boolean bits.
 * Quantification over the selector k makes proofs pointwise. */
static Id selector(unsigned len) {
    Id t = B;
    while (len--) t = arrow(B, t);
    return var(300, t);
}
static Id apply(Id f, const Id *bits) {
    for (int i = 0; i < WIDTH; ++i) f = app(f, bits[i]);
    return f;
}

/* The final ripple carry of x + 1 is true iff the word equals UINT64_MAX.
 * Forward: project successive ANDs. Reverse: specialize the word equality
 * at an AND fold, beta-reduce, then transport the all-ones carry proof. */
static void overflow(void) {
    logic();
    Id bits[WIDTH], max[WIDTH], carry[WIDTH+1] = {truth}, k = selector(WIDTH);
    for (int i = 0; i < WIDTH; ++i) {
        bits[i] = var(i, B);
        max[i] = truth;
        carry[i+1] = both(bits[i], carry[i]);
    }
    Id x = lam(k, apply(k, bits)), ones = lam(k, apply(k, max));
    Id over = carry[WIDTH], full = eq(x, ones);
    goal(eq(over, full));

    Id eq_bit[WIDTH], c = assume(over);
    for (int i = WIDTH-1; i >= 0; --i) {
        eq_bit[i] = ded(project(bits[i], carry[i], c, 0), tr());
        if (i) c = project(bits[i], carry[i], c, 1);
    }
    Id word = refl(k);
    for (int i = 0; i < WIDTH; ++i) word = comb(word, eq_bit[i]);
    Id full_if_over = lift(k, word);
    Id fold = over, top = truth, all_max = tr();
    for (int i = WIDTH-1; i >= 0; --i) {
        fold = lam(bits[i], fold);
        all_max = intro(truth, top, tr(), all_max);
        top = both(truth, top);
    }
    Id folded = at(x, ones, assume(full), fold);
    Id evaluate = reduce(fold, WIDTH, bits), evaluate_max = evaluate;
    for (int i = 0; i < WIDTH; ++i) evaluate_max = inst(evaluate_max, bits[i], truth);
    Id over_if_full = trans(sym(apply(fold, max), evaluate_max),
                            trans(sym(apply(fold, bits), folded), evaluate));
    ded(rewrite(over_if_full, all_max), full_if_over);
}

/* Gate-level mux and its read-when-true law, proved using implications. */
static Id mux(Id cond, Id a, Id b) {
    return both(imp(cond, a), imp(eq(cond, falsity), b));
}
static Id mux_true(Id cond, Id pc, Id a, Id b) {
    Id neg = eq(cond, falsity), l = imp(cond, a), r = imp(neg, b);
    Id never = rewrite(assume(neg), pc), x = var(500, B);
    Id pb = specialize(x, x, never, b, b);
    Id pack = intro(l, r, discharge(cond, a, assume(a)), discharge(neg, b, pb));
    Id unpack = mp(cond, a, project(l, r, assume(both(l, r)), 0), pc);
    return ded(pack, unpack);
}

/* ADD RAX,RAX vs SHL RAX,1. Live outputs: RAX and CF only.
 * Full adder: s = (a == b) == c; carry = (a == b) ? a : c.
 * Prove the diagonal case once, instantiate it at all 64 ripple stages. */
static void x86(void) {
    logic();
    Id u = var(101, B), v = var(102, B), w = var(103, B);
    Id sum = def(lam(u, lam(v, lam(w, eq(eq(u, v), w)))));
    Id cout = def(lam(u, lam(v, lam(w, mux(eq(u, v), u, w)))));
    Id k = selector(WIDTH+1), bits[WIDTH], c[WIDTH+1] = {falsity};
    Id add = k, shl = app(k, falsity);
    for (int i = 0; i < WIDTH; ++i) {
        Id b = bits[i] = var(i, B);
        add = app(add, ap3(sum, b, b, c[i]));
        c[i+1] = ap3(cout, b, b, c[i]);
        shl = app(shl, b);
    }
    goal(eq(lam(k, app(add, c[WIDTH])), lam(k, shl)));

    Id a = var(104, B), cin = var(105, B);
    Id par = eq(eq(a, a), cin);
    Id sum_eq = ded(ded(refl(a), assume(cin)), rewrite(assume(par), refl(a)));
    Id sum_diag = trans(red3(sum, a, a, cin), sum_eq);
    Id carry_diag = trans(red3(cout, a, a, cin), mux_true(eq(a, a), refl(a), a, cin));
    Id word = refl(k), prev = refl(falsity);
    for (int i = 0; i < WIDTH; ++i) {
        Id stage = inst(inst(sum_diag, a, bits[i]), cin, c[i]);
        word = comb(word, trans(stage, prev));
        prev = inst(inst(carry_diag, a, bits[i]), cin, c[i]);
    }
    lift(k, comb(word, prev));
}

/* Memory is word -> word. Read after write at a symbolic address, for
 * an arbitrary bit selector. No native array axiom or extensionality. */
static void memory(void) {
    logic();
    Id k = selector(WIDTH), word = arrow(term[k].type, B);
    Id m = var(1, arrow(word, word)), i = var(2, word), j = var(3, word), v = var(4, word);
    Id new_bit = app(v, k), old_bit = ap2(m, i, k);
    Id store = lam(j, lam(k, mux(eq(i, j), new_bit, ap2(m, j, k))));
    goal(eq(ap2(store, i, k), new_bit));
    trans(red2(store, i, k), mux_true(eq(i, i), refl(i), new_bit, old_bit));
}

static void instantiation(void) {
    reset();
    Id a = make(K_TVAR, 42, 0, 0), x = var(1, a), y = var(1, B), z = var(2, B);
    Id t = lam(z, y);
    goal(eq(t, t));
    /* The distinct free x and bound y acquire the same name and type. */
    emit(K_INST_TYPE, refl(lam(y, x)), a, B);
}

static int check(void) { return k2_check(&scratch, stream, ns, stream + ns, n - ns); }
static unsigned rejected, mutations;
static void reject(const char *why) {
    require(!check(), why);
    ++rejected;
}

/* Negative cases terminate in a well-formed REFL wherever possible, so
 * ignoring the preceding ill-formed instruction would accept the proof. */
static void negative(void) {
    logic();
    Id p = var(1, B), q = var(2, B), x = var(3, I);
    goal(truth);
    size_t start = n;
    unsigned start_slot = slots;
#define INVALID(label, command) do { \
    n = start; slots = start_slot; \
    memset(proof_cache, 0, sizeof(proof_cache)); \
    memset(cache, 0, sizeof(cache)); \
    command; tr(); reject(label); \
} while (0)
    INVALID("bad opcode", stream[n++] = 255);
    INVALID("null reference", refl(0));
    INVALID("forward reference", refl(65535));
    INVALID("self reference", refl(slots));
    INVALID("recursive type", arrow(B, slots));
    INVALID("type as term", refl(B));
    INVALID("term as type", var(1, p));
    INVALID("type of types", arrow(B, arrow(p, B)));
    INVALID("term as theorem", trans(p, q));
    INVALID("self application", app(p, p));
    INVALID("wrong domain", app(identity, x));
    INVALID("malformed lambda", lam(identity, p));
    INVALID("bad beta", beta(app(eqc(B), p)));
    INVALID("assume non-bool", assume(x));
    INVALID("bad transitivity", trans(refl(p), refl(q)));
    INVALID("not equality", trans(assume(p), assume(q)));
    INVALID("bad application congruence", comb(refl(p), refl(q)));
    INVALID("equality mismatch", rewrite(refl(p), assume(q)));
    INVALID("abstract constant", lift(identity, refl(q)));
    INVALID("inst not variable", inst(refl(p), identity, identity));
    INVALID("inst wrong type", inst(refl(p), p, x));
    INVALID("instantiate bool", emit(K_INST_TYPE, refl(p), B, I));
    INVALID("unfold variable", emit(K_UNFOLD, p, 0, 0));
    INVALID("extend after statement", def(identity));
    INVALID("second goal", emit(K_GOAL, p, 0, 0));
    INVALID("hypothesis capacity", for (unsigned i = 0; i < 65; ++i) assume(var(i, B)));
    INVALID("depth bound", Id t = B; for (unsigned i = 0; i < K_DEPTH; ++i) t = arrow(B, t));
    INVALID("DAG work bound", Id t = p; for (int i = 0; i < 25; ++i) t = both(t, t); lam(q, t));
    require(!scratch.fuel, "shared DAG exhausted fuel");
#undef INVALID
    logic(); def(var(1, B)); goal(truth); tr(); reject("free definition");
    logic();
    Id alpha = make(K_TVAR, 1, 0, 0), u = var(1, alpha);
    def(eq(lam(u, u), lam(u, u))); goal(truth); tr(); reject("hidden type variable");
    logic(); emit(K_DEF, slots, 0, 0); goal(truth); tr(); reject("recursive definition");
    logic(); tr(); goal(truth); refl(identity); reject("proof in statement");
    logic(); goal(truth); tr(); stream[n++] = 0; reject("trailing byte");
    logic(); goal(truth);
    while (slots < K_CAP - 1) emit(K_VAR, 123, B, 0);
    tr();
    require(check(), "last valid slot");
    stream[n++] = K_REFL;
    stream[n++] = identity;
    stream[n++] = identity >> 8;
    reject("wire capacity");
    logic(); goal(identity); tr(); reject("non-boolean goal");
    logic(); goal(truth); reject("missing proof");
    logic(); goal(falsity); tr(); reject("goal not pinned");
    logic(); goal(falsity); assume(falsity); reject("open hypothesis");
    logic(); p = var(1, B); q = var(2, B);
    goal(eq(p, q)); ded(assume(p), assume(q)); reject("wrong antisymmetry discharge");
    logic(); p = var(1, B); goal(falsity);
    Id forged = lift(p, ded(assume(p), tr()));
    from_true(falsity, ded(inst(forged, p, truth), tr()));
    reject("ABS captures hypothesis");
    logic(); p = var(1, B); goal(imp(p, falsity));
    discharge(p, falsity, inst(assume(p), p, falsity)); reject("stale INST hypothesis");
    logic(); alpha = make(K_TVAR, 1, 0, 0);
    p = app(var(1, arrow(alpha, B)), var(1, alpha)); q = app(var(1, arrow(B, B)), var(1, B));
    goal(imp(p, q)); discharge(p, q, emit(K_INST_TYPE, assume(p), alpha, B));
    reject("stale INST_TYPE hypothesis");
    logic(); p = var(1, B); q = var(2, B);
    Id redex = app(lam(p, lam(q, p)), q);
    goal(eq(redex, lam(q, q))); beta(redex); reject("beta capture");
    logic(); p = var(1, B); q = var(2, B);
    goal(eq(identity, identity)); inst(refl(lam(q, p)), p, q); reject("INST capture");
    logic(); alpha = make(K_TVAR, 1, 0, 0); p = var(1, B); q = var(1, alpha);
    goal(eq(identity, identity)); emit(K_INST_TYPE, refl(lam(p, q)), alpha, B);
    reject("INST_TYPE capture");

    logic(); p = var(1, B); q = var(2, B);
    redex = app(lam(p, lam(q, p)), q);
    goal(eq(redex, lam(p, q))); beta(redex); require(check(), "capture-avoiding beta");
    logic(); p = var(1, B); q = var(2, B);
    Id normal = lam(p, q);
    goal(eq(normal, normal)); inst(refl(lam(q, p)), p, q);
    require(check(), "capture-avoiding INST");
    instantiation();
    for (size_t i = 0; i < ns; ++i) {
        require(!k2_check(&scratch, stream, i, stream+ns, n-ns), "statement truncation");
        ++mutations;
    }
    for (size_t i = ns; i < n; ++i) {
        require(!k2_check(&scratch, stream, ns, stream+ns, i-ns), "proof truncation");
        ++mutations;
    }
    /* No mutation of a proof can establish false with this fixed statement. */
    propositional();
    stream[ns-2] = falsity & 255;
    stream[ns-1] = falsity >> 8;
    for (size_t i = ns; i < n; ++i) for (int j = 0; j < 8; ++j) {
        stream[i] ^= 1u << j;
        require(!check(), "bit mutation");
        stream[i] ^= 1u << j;
        ++mutations;
    }
}

/* Hardware cross-check of the model's live outputs and the overflow
 * predicate on edge cases and reproducible pseudorandom inputs. */
static void hardware(uint64_t x) {
    uint64_t a = x, b = x, model = 0;
    unsigned char cf_a, cf_b;
    __asm__("addq %0,%0; setc %1" : "+r"(a), "=qm"(cf_a) : : "cc");
    __asm__("shlq $1,%0; setc %1" : "+r"(b), "=qm"(cf_b) : : "cc");
    unsigned carry = 0, overflow_bit = 1;
    for (int i = 0; i < WIDTH; ++i) {
        unsigned bit = (x >> i) & 1;
        model |= (uint64_t)carry << i;
        carry = bit;
        overflow_bit &= bit;
    }
    require(a == model && a == b && carry == cf_a && cf_a == cf_b, "CPU differential");
    require(overflow_bit == (x + 1 < x), "u64 overflow");
}

static void save(const char *file, const uint8_t *bytes, size_t len) {
    FILE *f = fopen(file, "wb");
    require(f && fwrite(bytes, 1, len, f) == len && !fclose(f), "write certificate");
}

int main(int argc, char **argv) {
    if (argc == 3) {
        x86();
        save(argv[1], stream, ns);
        save(argv[2], stream+ns, n-ns);
        return 0;
    }
    require(argc == 1, "usage: bench [statement proof]");
    negative();
    printf("negative_soundness_rejected=%u mutations_rejected=%u\n", rejected, mutations);
    uint64_t x = 1;
    hardware(0); hardware(UINT64_MAX); hardware(UINT64_C(1) << 63);
    for (int i = 0; i < 100000; ++i) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        hardware(x);
    }
    const struct { const char *name; void (*build)(void); } suite[] = {
        {"logic", propositional}, {"predicate", predicate}, {"induction", induction},
        {"linear", linear}, {"u64", overflow}, {"x86", x86}, {"memory", memory}, {"types", instantiation}
    };
    enum { N = sizeof(suite)/sizeof(*suite), REPS = 200 };
    unsigned total = 0, steps = 0, proof = 0;
    clock_t elapsed = 0;
    for (unsigned i = 0; i < N; ++i) {
        const char *label = suite[i].name;
        suite[i].build();
        require(check(), label);
        clock_t start = clock();
        for (unsigned r = 0; r < REPS; ++r) require(check(), label);
        clock_t dt = clock() - start;
        require(dt > 0, "clock");
        elapsed += dt;
        total += n;
        proof += n-ns;
        steps += scratch.steps;
        printf("%-10s statement=%4zu proof=%5zu steps=%4u nodes=%5u us/check=%7.2f\n",
               label, ns, n-ns, scratch.steps, scratch.count-1,
               (double)dt * 1e6 / (REPS * CLOCKS_PER_SEC));
    }
    printf("arena_bytes=%zu total_steps=%u check_steps_per_sec=%.0f "
           "avg_proof_bytes=%.2f avg_certificate_bytes=%.2f\n",
           sizeof(scratch), steps * REPS, (double)steps * REPS * CLOCKS_PER_SEC / elapsed,
           (double)proof / N, (double)total / N);
    return 0;
}
