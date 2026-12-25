#include "decode.h"

/* This is a release gate for the emitted, closed-world integer subset. No
   unknown instructions, unresolved transfers, back edges or budget overruns
   are treated as fallthrough. Resource limits affect acceptance, not safety. */
enum { WORDS = 512, FRAMES = 64, SPLITS = 32, STEPS = 1000000 };
enum { UNKNOWN, CONST, STACK, INPUT };
enum { CF = 1, PF = 2, ZF = 4, SF = 8, OF = 16, FLAGS = 31 };
typedef struct { uint64_t n; unsigned kind, secret; } Value;
typedef struct { uint64_t start, ret; unsigned floor; } Frame;
typedef struct {
    Value r[16], slot[WORDS];
    Frame frame[FRAMES];
    unsigned level, peak, flags, spilled, feasible, split;
    int zero;
} State;
typedef struct {
    const unsigned char *code;
    uint64_t base, size, pc;
    const Policy *policy;
    Proof out;
    unsigned minimum, witnessed;
} Check;

static Value literal(uint64_t x) { return (Value){x, CONST, 0}; }
static Value unknown(unsigned secret) { return (Value){0, UNKNOWN, secret}; }
static void fail(Check *v, enum Failure f) {
    if (!v->out.error) { v->out.error = f; v->out.error_pc = v->pc; }
}
static void leak(Check *v, enum Leak k) {
    if (!v->out.leak) { v->out.leak = k; v->out.leak_pc = v->pc; }
}
static unsigned depth(const State *s) { return (unsigned)-s->r[SP].n; }
static void resize(Check *v, State *s, Value rsp) {
    uint64_t d = -rsp.n;
    if (rsp.kind != STACK || rsp.secret) fail(v, DYNAMIC_STACK);
    else if (d > 8 * WORDS) fail(v, LIMIT);
    else if ((d & 7) || d < s->frame[s->level].floor) fail(v, UNBALANCED);
    else {
        s->r[SP] = rsp;
        if (d > s->peak) s->peak = (unsigned)d;
    }
}
static void push(Check *v, State *s, Value x) {
    Value sp = s->r[SP]; sp.n -= 8;
    resize(v, s, sp);
    if (!v->out.error) s->slot[depth(s) / 8 - 1] = x;
    s->spilled |= x.secret;
}
static Value pop(Check *v, State *s) {
    unsigned d = depth(s);
    if (d <= s->frame[s->level].floor) { fail(v, UNBALANCED); return unknown(1); }
    s->r[SP].n += 8;
    return s->slot[d / 8 - 1];
}
static Value address(const State *s, Arg a, uint64_t next) {
    Value addr = a.base == RIP ? literal(next) : a.base == NO_REG ? literal(0) : s->r[a.base];
    addr.n += a.val;
    if (addr.kind == INPUT) addr.kind = UNKNOWN;
    if (a.index >= 0) {
        Value i = s->r[a.index];
        addr.secret |= i.secret;
        if (i.kind != CONST) addr.kind = UNKNOWN;
        addr.n += a.scale * i.n;
    }
    return addr;
}
static Value load(Check *v, State *s, Arg a, unsigned width, uint64_t next) {
    if (a.r == IMMEDIATE) return literal(a.val);
    if (a.r >= 0) return s->r[a.r];
    Value p = address(s, a, next);
    if (p.secret) leak(v, SECRET_ADDRESS);
    if (p.kind == STACK) {
        uint64_t d = -p.n;
        if (d > depth(s) || d < width || (d & 7)) return unknown(1);
        Value slot = s->slot[d / 8 - 1];
        return width == 8 ? slot : unknown(slot.secret);
    }
    if (p.kind != CONST || p.n > UINT64_MAX - width)
        return unknown(s->spilled || v->policy->count != 0);
    for (size_t i = 0; i < v->policy->count; ++i) {
        Region range = v->policy->regions[i];
        if (p.n < range.hi && range.lo < p.n + width) return unknown(1);
    }
    return unknown(0);
}
static void store(Check *v, State *s, Arg a, unsigned width, Value x, uint64_t next) {
    if (width < 8) {
        if (x.kind == CONST) x.n &= width == 4 ? UINT32_MAX : UINT8_MAX;
        else x.kind = UNKNOWN;
    }
    if (a.r == SP) resize(v, s, x);
    else if (a.r >= 0) {
        if (width == 1) x = unknown(x.secret | s->r[a.r].secret);
        s->r[a.r] = x;
    } else {
        Value p = address(s, a, next);
        if (p.secret) leak(v, SECRET_ADDRESS);
        uint64_t d = -p.n;
        /* Live aligned locals only. No alias of saved return addresses. */
        if (p.kind != STACK || d > depth(s) || d <= s->frame[s->level].floor || (d & 7)) {
            fail(v, BAD_STORE); return;
        }
        Value *slot = &s->slot[d / 8 - 1];
        *slot = width == 8 ? x : unknown(x.secret | slot->secret);
        s->spilled |= x.secret;
    }
}
static unsigned condition(int cc) {
    static const unsigned use[] = { OF, CF, ZF, CF | ZF, SF, PF, SF | OF, ZF | SF | OF };
    return use[cc / 2];
}
static void data_op(Check *v, State *s, Ins i, uint64_t next) {
    unsigned w = i.width;
    if (i.op == LEA) { store(v, s, i.d, w, address(s, i.s, next), next); return; }
    if (i.op == SIGN) { s->r[DX] = unknown(s->r[AX].secret); return; }
    if (i.op == SET) {
        store(v, s, i.d, 1, unknown(!!(s->flags & condition(i.cc))), next); return;
    }
    if (i.op == DIV) {
        Value divisor = load(v, s, i.d, w, next);
        unsigned t = divisor.secret | s->r[AX].secret | s->r[DX].secret;
        if (t) leak(v, SECRET_DIV);
        s->r[AX] = s->r[DX] = unknown(t);
        s->flags = FLAGS; s->zero = -1; /* undefined flags cannot certify a branch */
        return;
    }
    int unary = i.op == INC || i.op == DEC;
    Value y = unary ? literal(1) : load(v, s, i.s, i.op == ZX ? 1 : w, next);
    if (i.op == MOV || i.op == ZX) {
        if (i.op == ZX && y.kind == CONST) y.n &= 255;
        store(v, s, i.d, w, y, next); return;
    }
    Value x = load(v, s, i.d, w, next);
    unsigned taint = x.secret | y.secret;
    if (i.op == CMOV) {
        store(v, s, i.d, w, unknown(taint | !!(s->flags & condition(i.cc))), next); return;
    }
    int same = i.d.r >= 0 && i.d.r == i.s.r && !unary;
    int clears = same && (i.op == XOR || i.op == SUB || i.op == CMP);
    int logic = i.op == TEST || i.op == OR || i.op == XOR || i.op == AND;
    if (clears) taint = 0;
    unsigned flags = taint ? FLAGS : 0;
    if (logic) flags &= ~(CF | OF);
    if (unary) flags = (flags & ~CF) | (s->flags & CF);
    if (i.op == MUL) flags |= ZF | PF | SF;
    s->flags = flags;
    Value result = unknown(taint);
    if (clears) result = literal(0);
    else if ((i.op == ADD || i.op == SUB || unary) && y.kind == CONST &&
             (x.kind == CONST || x.kind == STACK)) {
        result = x; result.n += (i.op == SUB || i.op == DEC) ? -y.n : y.n;
    }
    s->zero = -1;
    if (clears) s->zero = 1;
    else if (i.op == TEST && same && x.kind == CONST)
        s->zero = !(x.n & (w == 4 ? UINT32_MAX : UINT64_MAX));
    else if (i.op == TEST && same && x.kind == INPUT) s->zero = 2;
    if (i.op != TEST && i.op != CMP) store(v, s, i.d, w, result, next);
}

static void terminal(Check *v, State *s) {
    if (s->level || depth(s)) { fail(v, UNBALANCED); return; }
    if (s->peak > v->out.peak) v->out.peak = s->peak;
    if (s->peak < v->minimum) v->minimum = s->peak;
    if (s->feasible && s->peak > v->witnessed) v->witnessed = s->peak;
    ++v->out.paths;
}
static void walk(Check *v, State *s, uint64_t pc, unsigned nested) {
    while (!v->out.error) {
        v->pc = pc;
        if (pc < v->base || pc - v->base >= v->size) { fail(v, OUTSIDE_TEXT); return; }
        if (++v->out.instructions > STEPS) { fail(v, LIMIT); return; }
        size_t off = pc - v->base;
        Ins i = decode(v->code + off, v->size - off);
        uint64_t next = pc + i.len;
        switch (i.op) {
        case BAD: fail(v, UNSUPPORTED); return;
        case NOP: break;
        case PUSH: push(v, s, load(v, s, i.d, 8, next)); break;
        case POP: {
            Value x = pop(v, s); store(v, s, i.d, 8, x, next); break;
        }
        case LEAVE:
            resize(v, s, s->r[BP]);
            if (!v->out.error) s->r[BP] = pop(v, s);
            break;
        case RET:
            if (!s->level) { terminal(v, s); return; }
            if (depth(s) != s->frame[s->level].floor) { fail(v, UNBALANCED); return; }
            next = s->frame[s->level--].ret;
            s->r[SP].n += 8;
            break;
        case SYSCALL:
            if (s->r[AX].kind != CONST || (s->r[AX].n != 60 && s->r[AX].n != 231)) {
                fail(v, UNSUPPORTED); return;
            }
            terminal(v, s); return;
        case CALL: case JMP: case JCC: {
            uint64_t target = next + i.d.val;
            if (i.d.r != IMMEDIATE) {
                Value to = load(v, s, i.d, 8, next);
                if (to.secret) leak(v, SECRET_INDIRECT);
                if (to.kind != CONST) { fail(v, UNKNOWN_TARGET); return; }
                target = to.n;
            }
            if (i.op == CALL) {
                for (unsigned j = 0; j <= s->level; ++j)
                    if (s->frame[j].start == target) { fail(v, RECURSION); return; }
                if (s->level + 1 == FRAMES) { fail(v, LIMIT); return; }
                push(v, s, literal(next));
                s->frame[++s->level] = (Frame){target, next, depth(s)};
                next = target; break;
            }
            if (i.op == JCC) {
                if (s->flags & condition(i.cc)) leak(v, SECRET_BRANCH);
                int z = i.cc == 4 || i.cc == 5;
                if (z && (s->zero == 0 || s->zero == 1)) {
                    if (s->zero != (i.cc == 4)) break;
                } else {
                    if (nested >= SPLITS) { fail(v, LIMIT); return; }
                    /* A first test of an unconstrained input admits both
                       outcomes. Other splits need equal peaks or a witness. */
                    s->feasible &= !s->split && z && s->zero == 2;
                    s->split = 1;
                    if (target < next) { fail(v, BACK_EDGE); return; }
                    /* Explicit byte copy keeps freestanding builds independent of libc. */
                    State taken;
                    for (size_t j = 0; j < sizeof taken; ++j)
                        ((unsigned char *)&taken)[j] = ((const unsigned char *)s)[j];
                    walk(v, &taken, target, nested + 1);
                    break;
                }
            }
            if (target < next) { fail(v, BACK_EDGE); return; }
            next = target; break;
        }
        default: data_op(v, s, i, next); break;
        }
        pc = next;
    }
}

/* Parse bytes, not host ELF structs. Accept static ET_EXEC with a single
   non-writable, executable, file-backed PT_LOAD and no dynamic loader. */
static int text(Check *v, const unsigned char *p, size_t n) {
    if (!p || n < 64 || le(p, 7) != 0x010102464c457f || le(p + 16, 8) != 0x1003e0002 ||
        le(p + 52, 2) != 64 || le(p + 54, 2) != 56) return 0;
    uint64_t ph = le(p + 32, 8), count = le(p + 56, 2);
    if (!count || ph > n || count > (n - ph) / 56) return 0;
    for (uint64_t i = 0; i < count; ++i) {
        const unsigned char *h = p + ph + i * 56;
        uint64_t type = le(h, 4), flags = le(h + 4, 4);
        if (type == 2 || type == 3) return 0;
        if (type != 1) continue;
        uint64_t off = le(h + 8, 8), base = le(h + 16, 8);
        uint64_t size = le(h + 32, 8), mem = le(h + 40, 8);
        if (off > n || size > n - off || mem < size || mem > UINT64_MAX - base ||
            ((base ^ off) & 4095)) return 0;
        if (flags & 1) {
            if (v->code || (flags & 2) || !size) return 0;
            v->base = base; v->size = size; v->code = p + off;
        }
    }
    if (!v->code) return 0;
    for (uint64_t i = 0; i < count; ++i) {
        const unsigned char *h = p + ph + i * 56;
        if (le(h, 4) != 1 || (le(h + 4, 4) & 1) || !le(h + 40, 8)) continue;
        uint64_t base = le(h + 16, 8), last = base + le(h + 40, 8) - 1;
        if ((base >> 12) <= ((v->base + v->size - 1) >> 12) && (last >> 12) >= (v->base >> 12)) return 0;
    }
    v->pc = le(p + 24, 8);
    return 1;
}
Proof verify_elf(const unsigned char *image, size_t len, const Policy *policy) {
    Check v = {.policy = policy, .minimum = UINT32_MAX};
    if (!text(&v, image, len)) return (Proof){.error = BAD_ELF};
    if (!policy || (policy->count && !policy->regions) || ((policy->known | policy->secret) & (1 << SP)) ||
        (policy->known & policy->secret)) return (Proof){.error = BAD_POLICY};
    for (size_t i = 0; i < policy->count; ++i)
        if (policy->regions[i].lo >= policy->regions[i].hi) return (Proof){.error = BAD_POLICY};
    State s;
    for (size_t i = 0; i < sizeof s; ++i) ((unsigned char *)&s)[i] = 0;
    s.feasible = 1; s.zero = -1;
    for (unsigned i = 0; i < 16; i++)
        s.r[i] = policy->known & (1 << i) ? literal(policy->value[i]) :
                 (Value){0, INPUT, (policy->secret >> i) & 1};
    s.r[SP] = (Value){0, STACK, 0};
    s.frame[0].start = v.pc;
    walk(&v, &s, v.pc, 0);
    if (!v.out.error && (v.out.peak != v.minimum && v.out.peak != v.witnessed)) fail(&v, INEXACT);
    return v.out;
}
