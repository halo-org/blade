#include "mir.h"

/* Keep an explicit substitution for every deleted definition. Compact in
   source order so every surviving use is renamed, including phi inputs. */
static void compact(Function *f, const Id *replace)
{
    Id map[REGISTERS] = {0, 1};
    Id dst = 2;
    for (Id i = 2; i < f->end; ++i) {
        if (replace[i] < i) {
            map[i] = map[replace[i]];
            continue;
        }
        Row r = f->rows[i];
        r.a = map[r.a];
        r.b = map[r.b];
        map[i] = dst;
        f->rows[dst++] = r;
    }
    f->end = dst;
}

static void prune(Program *p)
{
    bool used[FUNCTIONS] = {true};
    Id map[FUNCTIONS];
    unsigned n = 0;
    for (unsigned i = 0; i < p->count; ++i) {
        if (!used[i]) continue;
        Function *f = p->fn + i;
        for (Id j = 2; j < f->end; ++j)
            if (f->rows[j].op == CALL) used[f->rows[j].imm] = true;
        map[i] = n;
        p->fn[n++] = *f;
    }
    p->count = n;
    for (unsigned i = 0; i < n; ++i)
        for (Id j = 2; j < p->fn[i].end; ++j) {
            Row *r = p->fn[i].rows + j;
            if (r->op == CALL) r->imm = map[r->imm];
        }
}

static bool witness(const Program *p, const Input *in, Mode mode)
{
    if (!valid(p)) return false;
    Output ref = interpret(p, in);
    Output mutated = execute(p, in, mode);
    if (!differs(&ref, &mutated)) return false;
    Output clean = execute(p, in, CORRECT);
    return !differs(&ref, &clean);
}

static bool attempt(Program *p, const Input *in, Mode mode, unsigned fn, const Id *replace)
{
    Program trial = *p;
    compact(trial.fn + fn, replace);
    prune(&trial);
    if (!witness(&trial, in, mode)) return false;
    CHECK(size(&trial) < size(p));
    *p = trial;
    return true;
}

/* Delete either arm plus its control markers, or inline one loop iteration.
   This reaches valid reductions that no single contiguous cut can express. */
static bool flatten(Program *p, const Input *in, Mode mode, unsigned fn)
{
    Function *f = p->fn + fn;
    for (Id i = 2; i < f->end; ++i) {
        Row r = f->rows[i];
        if (r.op != IF && r.op != LOOP) continue;
        Id edge = boundary(f, i), map[REGISTERS];
        for (Id j = 2; j < f->end; ++j) map[j] = j;
        if (r.op == LOOP) {
            map[i] = r.a;
            map[edge] = f->rows[edge].a;
            if (attempt(p, in, mode, fn, map)) return true;
        } else {
            Id phi = boundary(f, edge);
            for (unsigned arm = 0; arm < 2; ++arm) {
                map[i] = map[edge] = 0;
                for (Id j = i + 1; j < edge; ++j) map[j] = arm ? 0 : j;
                for (Id j = edge + 1; j < phi; ++j) map[j] = arm ? j : 0;
                map[phi] = arm ? f->rows[phi].b : f->rows[phi].a;
                if (attempt(p, in, mode, fn, map)) return true;
            }
        }
    }
    return false;
}

/* Inline a call by splicing in the callee with its parameters mapped to
   actuals. A single-use callee disappears, so this also reduces row count. */
static bool splice(Program *p, const Input *in, Mode mode, unsigned fn, Id call)
{
    const Function *f = p->fn + fn;
    Row site = f->rows[call];
    const Function *g = p->fn + site.imm;
    if (f->end + g->end - 4 > REGISTERS) return false;
    Program trial = *p;
    Function *dst = trial.fn + fn;
    Id outer[REGISTERS], inner[REGISTERS] = {site.a, site.b};
    for (Id i = 0; i < call; ++i) outer[i] = i;
    dst->end = call;
    for (Id i = 2; i + 1 < g->end; ++i) {
        Row r = g->rows[i];
        r.a = inner[r.a];
        r.b = inner[r.b];
        inner[i] = dst->end;
        dst->rows[dst->end++] = r;
    }
    outer[call] = inner[g->rows[g->end - 1].a];
    for (Id i = call + 1; i < f->end; ++i) {
        Row r = f->rows[i];
        r.a = outer[r.a];
        r.b = outer[r.b];
        outer[i] = dst->end;
        dst->rows[dst->end++] = r;
    }
    prune(&trial);
    if (size(&trial) >= size(p) || !witness(&trial, in, mode)) return false;
    *p = trial;
    return true;
}

/* Delta debugging: coarse-to-fine chunk deletion, then every individual
   row with every earlier replacement. The verifier checks dominance,
   index bounds and work limits before either execution. */
static bool reduce(Program *p, const Input *in, Mode mode)
{
    /* All signatures agree. Try using a callee directly as entry before
       shrinking its body, eliminating wrappers and unrelated side effects. */
    for (unsigned root = p->count - 1; root; --root) {
        Program trial = *p;
        trial.fn[0] = trial.fn[root];
        prune(&trial);
        if (witness(&trial, in, mode)) {
            CHECK(size(&trial) < size(p));
            *p = trial;
            return true;
        }
    }
    for (unsigned fn = 0; fn < p->count; ++fn) {
        Function *f = p->fn + fn;
        Id map[REGISTERS];
        for (Id width = f->end - 3; width; width /= 2) {
            Id stride = width > 1 ? width / 2 : 1;
            for (Id lo = 2; lo + width < f->end; lo += stride) {
                /* No substitution can repair unmatched control markers. */
                unsigned count[OPS] = {0};
                for (Id j = lo; j < lo + width; ++j) ++count[f->rows[j].op];
                if (count[IF] != count[ELSE] || count[IF] != count[PHI] ||
                    count[LOOP] != count[NEXT]) continue;
                bool used = false;
                for (Id j = lo + width; j < f->end && !used; ++j) {
                    Row r = f->rows[j];
                    used = r.a - lo < width || r.b - lo < width;
                }
                for (Id i = 2; i < f->end; ++i) map[i] = i;
                for (Id fallback = 0; fallback < (used ? lo : 1); ++fallback) {
                    for (Id k = lo; k < lo + width; ++k) map[k] = fallback;
                    if (attempt(p, in, mode, fn, map)) return true;
                }
            }
        }
        if (flatten(p, in, mode, fn)) return true;
        for (Id i = 2; i + 1 < f->end; ++i) {
            if (f->rows[i].op == CALL && splice(p, in, mode, fn, i)) return true;
            /* Observe an intermediate instead of the entire suffix. */
            if (i + 2 >= f->end) continue;
            Program trial = *p;
            trial.fn[fn].end = i + 2;
            trial.fn[fn].rows[i + 1] = (Row){RET, i, 0, 0};
            prune(&trial);
            if (witness(&trial, in, mode)) {
                *p = trial;
                return true;
            }
        }
    }
    return false;
}

/* Freeze live-ins at their observed values. This can isolate a single
   expression from a particular loop iteration without unrolling it. */
typedef struct {
    const Input *in;
    Mode mode;
    Program best;
} Slice;

static Id literal(Function *f, const Input *in, Word v)
{
    if (v == in->a) return 0;
    if (v == in->b) return 1;
    for (Id i = 2; i < f->end; ++i)
        if (f->rows[i].imm == v) return i;
    f->rows[f->end] = (Row){CONST, 0, 0, v};
    return f->end++;
}

static void isolate(void *ctx, Row r, Word a, Word b)
{
    Slice *slice = ctx;
    Program trial = {.count = 1};
    Function *f = trial.fn;
    f->end = 2;
    r.a = literal(f, slice->in, a);
    r.b = literal(f, slice->in, b);
    Id result = f->end;
    f->rows[f->end++] = r;
    f->rows[f->end++] = (Row){RET, result, 0, 0};
    if (size(&trial) < size(&slice->best) && witness(&trial, slice->in, slice->mode))
        slice->best = trial;
}

void shrink(Program *p, const Input *in, Mode mode)
{
    CHECK(witness(p, in, mode));
    while (reduce(p, in, mode)) {}
    if (size(p) > 4) {
        Slice slice = {in, mode, *p};
        trace(p, in, isolate, &slice);
        *p = slice.best;
        while (reduce(p, in, mode)) {}
    }
    CHECK(witness(p, in, mode));
}
