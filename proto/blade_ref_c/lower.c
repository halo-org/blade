#include "ir.h"

Module mir;
Function function[NF];
int domain = 1, cells;
uint64_t stack_limit, helper_limit = STACK_MAX;

/* Fixed arrays are exclusive owners. A parameter borrows one non-escaping
   region for a call; write access must be declared and forwarded. */
enum { LOCALS = 32 };
typedef struct { int name, type, id; bool mutable; } Binding;
typedef struct { Binding slot[LOCALS]; int n; } Env;
static Env env;
static Function *fn;
static Fn *code;
static int block, base, result;
static bool ghost;

static int type_of(int node) {
    if (is(node, "u64")) return U64;
    if (is(node, "u8")) return U8;
    if (is(node, "bool")) return BOOLEAN;
    if (is(node, "array") && ast[node].list && (is(child(node, 0), "u64") || is(child(node, 0), "u8"))) {
        uint64_t n = numeric(child(node, 1));
        if (n && n <= CELLS) return (is(child(node, 0), "u8") ? BYTE_ARRAY : ARRAY_TYPE) + n;
    }
    reject(node, "unsupported.type", 0, 0);
}

static Binding *lookup(int n) {
    if (!ast[n].list)
        for (int i = 0; i < env.n; i++)
            if (same_name(env.slot[i].name, n)) return &env.slot[i];
    reject(n, "unbound", 0, 0);
}

static void bind(int name, int type, int id, bool mutable) {
    if (env.n == LOCALS) reject(name, "locals.limit", env.n, LOCALS);
    if (is(name, "result")) reject(name, "reserved.result", 0, 0);
    for (int i = 0; i < env.n; i++) if (same_name(env.slot[i].name, name))
        reject(name, "duplicate.local", 0, 0);
    env.slot[env.n++] = (Binding){name, type, id, mutable};
}

static int fresh(int n) {
    if (code->nb >= NB) reject(n, "blocks.limit", code->nb, NB);
    return code->nb++;
}

static int emit(int n, int type, Ins ins) {
    if (code->n + 1 >= NV) reject(n, "ssa.limit", code->n + 1, NV - 1);
    int id = append(code, block, ins);
    fn->site[id] = (Site){.node = n, .type = type};
    return id;
}

static int value_type(int id) { return fn->site[id].type; }
static int literal(int n, int type, uint64_t val) {
    if (type == U8 && val > UINT8_MAX) reject(n, "literal.overflow", val, UINT8_MAX);
    return emit(n, type, (Ins){.op = LIT, .k = val});
}
static void jump(int n, int dst) { emit(n, 0, (Ins){.op = JMP, .k = dst}); }
static int expr(int n, int expected_type);

static int invoke(int n, int name, int first) {
    if (ghost) reject(n, "spec.call", 0, 0);
    int f = 1;
    while (f < mir.n && !same_name(function[f].name, name)) f++;
    if (f == mir.n) reject(n, "unknown.call.or.effect", 0, 0);
    Function *callee = &function[f];
    Ins call = {.op = CALL, .k = f};
    int i = 0;
    for (int x = first; x < ast[n].end; x = ast[x].end, i++) {
        if (i >= callee->arity) reject(n, "arity", i+1, callee->arity);
        if (callee->type[i] >= ARRAY_TYPE) {
            Binding *b = lookup(x);
            if (callee->writes[i] && !b->mutable) reject(x, "capability.write", 0, 0);
            for (int j = 0; j < i; j++)
                if (b->id == call.v[j] && (callee->writes[j] || callee->writes[i]))
                    reject(x, "exclusive.alias", j, i);
        }
        call.v[i] = expr(x, callee->type[i]);
    }
    if (i != callee->arity) reject(n, "arity", i, callee->arity);
    while (i < 3) call.v[i++] = literal(n, U64, 0);
    return emit(n, callee->result, call);
}

static Binding *array_at(int name) {
    Binding *a = lookup(name);
    if (a->type < ARRAY_TYPE) reject(name, "array.required", a->type, ARRAY_TYPE);
    return a;
}

static int checked_index(int n, Binding *a, int index) {
    int i = expr(index, U64);
    int length = literal(n, U64, extent(a->type));
    emit(n, 0, (Ins){BOUNDS, {i, length}, 0});
    return i;
}

static int expression(int n, int want) {
    if (ast[n].literal) return literal(n, want == U8 ? U8 : U64, numeric(n));
    if (is(n, "true") || is(n, "false")) return literal(n, BOOLEAN, is(n, "true"));
    if (!ast[n].list) {
        if (is(n, "result") && result) return result;
        return lookup(n)->id;
    }
    if (is(n, "at") || is(n, "len")) {
        Binding *a = array_at(child(n, 0));
        if (is(n, "len")) return literal(n, U64, extent(a->type));
        int i = checked_index(n, a, child(n, 1));
        return emit(n, element(a->type), (Ins){LOAD64, {a->id, i}, 0});
    }
    Op op;
    if (is(n, "+")) op = ADD;
    else if (is(n, "-")) op = SUB;
    else if (is(n, "*")) op = MUL;
    else if (is(n, "^")) op = XOR;
    else return invoke(n, n, n+1);
    int x = expr(child(n, 0), want), ty = value_type(x);
    if (ty != U64 && ty != U8) reject(n, "numeric.required", ty, U64);
    int y = expr(child(n, 1), ty);
    return emit(n, ty, (Ins){op, {x, y}, 0});
}

static int expr(int n, int want) {
    int id = expression(n, want);
    if (want && want != value_type(id)) reject(n, "type.mismatch", value_type(id), want);
    return id;
}

static Site relation(int n) {
    enum Relation op = is(n, "<") || is(n, ">") ? BELOW :
        is(n, "<=") || is(n, ">=") ? AT_MOST : is(n, "==") ? EQUAL :
        is(n, "!=") ? DIFFERENT : NONE;
    int a, b;
    if (!op) {
        a = expr(n, BOOLEAN);
        b = literal(n, BOOLEAN, 1);
        op = EQUAL;
    } else {
        a = expr(child(n, 0), INFER);
        if (value_type(a) >= ARRAY_TYPE) reject(n, "scalar.required", 0, 0);
        b = expr(child(n, 1), value_type(a));
        if (is(n, ">") || is(n, ">=")) { int tmp = a; a = b; b = tmp; }
    }
    return (Site){n, 0, op, a, b};
}

static void claim(int n) {
    ghost = true;
    Site s = relation(n);
    ghost = false;
    int id = emit(n, 0, (Ins){COPY, {s.left}, 0});
    fn->site[id] = s;
}

static void condition(int n, int yes, int no) {
    Site s = relation(n);
    bool invert = s.relation == AT_MOST || s.relation == DIFFERENT;
    Op op = s.relation == EQUAL || s.relation == DIFFERENT ? BEQ : BLT;
    bool rev = s.relation == AT_MOST;
    emit(n, 0, branch(op, rev ? s.right : s.left, rev ? s.left : s.right,
                      invert ? no : yes, invert ? yes : no));
}

static void body(int node);
static void conditional(int n) {
    int yes = fresh(n), no = fresh(n);
    condition(child(n, 0), yes, no);
    Env before = env;
    block = yes;
    body(child(n, 1));
    int a = block;
    Env left = env;
    block = no;
    env = before;
    if (is(n, "if")) body(child(n, 2));
    int b = block;
    if (a < 0) return;
    if (b < 0) { env = left; block = a; return; }
    int join = fresh(n);
    jump(n, join);
    block = a;
    jump(n, join);
    block = join;
    for (int i = 0; i < env.n; i++) {
        int x = left.slot[i].id, y = env.slot[i].id;
        if (x == y) continue;
        env.slot[i].id = emit(n, value_type(x), (Ins){PHI, {a < b ? x : y, a < b ? y : x}, 0});
    }
}

static void loop(int n) {
    int saved = env.n, end = 0;
    bool counted = is(n, "for");
    int tail = child(n, counted ? 2 : 0);
    if (counted) {
        int begin = expr(child(n, 1), U64);
        end = expr(tail, U64);
        bind(child(n, 0), U64, begin, false);
    }
    int head = fresh(n), run = fresh(n), done = fresh(n);
    jump(n, head);
    block = head;
    int phi[LOCALS] = {0};
    for (int i = 0; i < env.n; i++) {
        Binding *v = &env.slot[i];
        if ((v->mutable || i == saved) && v->type < ARRAY_TYPE)
            phi[i] = v->id = emit(n, v->type, (Ins){PHI, {v->id}, 0});
    }
    int b = ast[tail].end;
    if (is(b, "invariant")) {
        CHILDREN(x, b) claim(x);
        b = ast[b].end;
    }
    if (!is(b, "body")) reject(b, "unsupported.loop.annotation", 0, 0);
    if (counted) emit(n, 0, branch(BLT, phi[saved], end, run, done));
    else condition(tail, run, done);
    block = run;
    body(b);
    if (block < 0) reject(n, "missing.backedge", 0, 0);
    if (counted) {
        int one = literal(n, U64, 1);
        env.slot[saved].id = emit(n, U64, (Ins){ADD, {phi[saved], one}, 0});
    }
    for (int i = 0; i < env.n; i++) if (phi[i]) {
        code->ins[phi[i]].v[1] = env.slot[i].id;
        env.slot[i].id = phi[i];
    }
    jump(n, head);
    block = done;
    env.n = saved;
}

static void variable(int n) {
    int name = child(n, 0), ty = type_of(child(n, 1));
    int init = child(n, 2);
    if (ty < ARRAY_TYPE) {
        int id = expr(init, ty);
        bind(name, ty, id, true);
        return;
    }
    int length = extent(ty);
    if (fn != function || !is(init, "values") || !ast[init].list)
        reject(init, "array.owner.required", 0, 0);
    if (cells + length > CELLS) reject(n, "workspace.limit", cells + length, CELLS);
    int off = literal(n, U64, 8 * cells);
    int ptr = emit(n, ty, (Ins){ADD, {base, off}, 0});
    cells += length;
    int i = 0;
    CHILDREN(x, init) {
        if (i >= length) reject(init, "array.length", i + 1, length);
        int index = literal(n, U64, i++);
        int v = expr(x, element(ty));
        emit(n, 0, (Ins){STORE64, {ptr, index, v}, 0});
    }
    if (i != length) reject(init, "array.length", i, length);
    bind(name, ty, ptr, true);
}

static void body(int node) {
    int saved = env.n;
    CHILDREN(n, node) {
        if (block < 0) reject(n, "unreachable", 0, 0);
        int name = child(n, 0);
        if (is(n, "var")) variable(n);
        else if (is(n, "let")) {
            int v = expr(child(n, 1), INFER);
            if (value_type(v) >= ARRAY_TYPE) reject(n, "copy.owner", 0, 0);
            bind(name, value_type(v), v, false);
        } else if (is(n, "set!")) {
            Binding *b = lookup(name);
            if (!b->mutable || b->type >= ARRAY_TYPE) reject(name, "immutable", 0, 0);
            b->id = expr(child(n, 1), b->type);
        } else if (is(n, "put")) {
            Binding *a = array_at(name);
            if (!a->mutable) reject(n, "capability.write", 0, 0);
            int i = checked_index(n, a, child(n, 1));
            int v = expr(child(n, 2), element(a->type));
            emit(n, 0, (Ins){STORE64, {a->id, i, v}, 0});
        } else if (is(n, "return")) {
            result = expr(name, fn->result);
            CHILDREN(x, fn->ensures) claim(x);
            emit(n, 0, (Ins){RET, {result}, 0});
            result = 0;
            block = -1;
        } else if (is(n, "assert")) claim(name);
        else if (is(n, "if") || is(n, "when")) conditional(n);
        else if (is(n, "while") || is(n, "for")) loop(n);
        else if (is(n, "call")) invoke(n, name, ast[name].end);
        else reject(n, "unsupported.statement", 0, 0);
    }
    env.n = saved;
}

static void signature(Function *f) {
    int node = f->node, params = child(node, 1), ty = child(node, 2);
    f->result = type_of(ty);
    if (f->result >= ARRAY_TYPE) reject(ty, "escape.owner", 0, 0);
    CHILDREN(p, params) {
        int i = f->arity++;
        if (i >= 3) reject(p, "arguments.limit", i+1, 3);
        f->param[i] = p;
        f->type[i] = type_of(child(p, 0));
    }
    int uses = ast[ty].end;
    if (!is(uses, "uses")) reject(uses, "unsupported.meta", 0, 0);
    bool declared[3] = {0};
    CHILDREN(effect, uses) {
        if (!ast[effect].list || (!is(effect, "write") && !is(effect, "read")))
            reject(effect, "ambient.effect", 0, 0);
        CHILDREN(x, effect) {
            int i = 0;
            while (i < f->arity && !same_name(f->param[i], x)) i++;
            if (i == f->arity || declared[i] || f->type[i] < ARRAY_TYPE)
                reject(x, "bad.capability", i, f->arity);
            f->writes[i] = is(effect, "write");
            declared[i] = true;
        }
    }
    for (int i = 0; i < f->arity; i++)
        if (f->type[i] >= ARRAY_TYPE && !declared[i]) reject(f->param[i], "missing.capability", i, 0);
    int bounds = ast[uses].end;
    uint64_t stack = numeric(child(child(bounds, 0), 0));
    uint64_t heap = numeric(child(child(bounds, 1), 0));
    f->fuel = numeric(child(child(bounds, 2), 0));
    if (stack > STACK_MAX || heap || !f->fuel || f->fuel > MAX_STEPS)
        reject(bounds, "resource.range", f->fuel, MAX_STEPS);
    if (f == function) stack_limit = stack;
    else if (stack < helper_limit) helper_limit = stack;
    int next = ast[bounds].end;
    if (is(next, "spec")) {
        f->requires = child(next, 0);
        f->ensures = child(next, 1);
        next = ast[next].end;
    }
    if (!is(next, "body")) reject(next, "unsupported.proof", 0, 0);
    f->body = next;
}

void derive(void) {
    int exports = child(1, 1), imports = child(1, 2);
    int name = child(exports, 0);
    if (!is(name, "main") || ast[name].end != ast[exports].end || ast[imports].end != imports + 1)
        reject(exports, "closed.module.required", 0, 0);
    mir.n = 1;
    for (int n = ast[imports].end; n < ast[1].end; n = ast[n].end) {
        if (!is(n, "fn")) reject(n, "unsupported.declaration", 0, 0);
        int id = child(n, 0);
        for (int f = 0; f < mir.n; f++) if (same_name(function[f].name, id))
            reject(id, "duplicate.function", 0, 0);
        int f = is(id, "main") ? 0 : mir.n++;
        if (f >= NF) reject(id, "functions.limit", f+1, NF);
        function[f].node = n;
        function[f].name = id;
        signature(&function[f]);
    }
    if (!function[0].node || function[0].arity > 1 ||
        (function[0].arity && function[0].type[0] != U64)) reject(exports, "entry.signature", 0, 0);
    if (function[0].arity) {
        int guard = child(function[0].requires, 0);
        if (!is(guard, "<") || !same_name(child(guard, 0), function[0].param[0]))
            reject(guard, "entry.domain", 0, INPUTS);
        uint64_t limit = numeric(child(guard, 1));
        if (!limit || limit > INPUTS) reject(guard, "entry.domain", limit, INPUTS);
        domain = (int)limit;
    }
    for (int f = 0; f < mir.n; f++) {
        code = &mir.fn[f];
        fn = &function[f];
        env.n = 0;
        block = fresh(fn->node);
        for (int j = 0; j < fn->arity; j++) {
            int id = emit(fn->param[j], fn->type[j], (Ins){.op = ARG, .k = j});
            bind(fn->param[j], fn->type[j], id, fn->writes[j]);
        }
        if (!f) base = emit(fn->node, ARRAY_TYPE, (Ins){.op = ARG, .k = 1});
        CHILDREN(x, fn->requires) claim(x);
        body(fn->body);
        if (block >= 0) reject(fn->body, "missing.return", 0, 0);
    }
}
