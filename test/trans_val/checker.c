#include "internal.h"
#include <setjmp.h>

/* Fail closed on unsupported encodings, missing relations or exhaustion. */
enum { NODES = 2048, SLOTS = TV_SLOTS, CUTS = 32, SAVED = 6, STEPS = 4096, PATH_DEPTH = 32 };
enum { AX, CX, DX, BX, SP, BP, SI, DI, GPRS = 16 };
static const uint8_t saved[SAVED] = { BX, BP, 12, 13, 14, 15 };
static const uint8_t args[] = { DI, SI, DX, CX };
typedef uint64_t Word;
typedef uint16_t Id; /* Interned exact expression. Zero means unknown. */
enum NodeKind { NUM, SUM, VAR, PRODUCT, AND, OR, XOR, SHR, EQ, LT, SIGN, TRUNC, ROT, INVERT };
typedef struct { Word k; Id op, a, b; } Node;
typedef struct {
    Id reg[TV_REGS];
    size_t pc;
} Mir;
typedef struct {
    Id loc[GPRS + SLOTS]; /* private slot i is at incoming rsp - 8*(i+1) */
    Id cf, zf, sf, above;
    size_t pc;
    unsigned depth, steps;
} X86;
typedef struct {
    size_t mp, xp;
    unsigned depth;
    uint8_t loc[TV_REGS + SAVED];
} Invariant;
typedef struct {
    TvMir mir;
    TvCode x;
    TvCert *out;
    const TvCert *in;
    size_t cursor;
    Node *node;
    Id table[2*NODES], count, zero, serial, initial[SAVED];
    unsigned steps;
    Invariant cut[CUTS];
    unsigned cuts;
    Word budget;
    Propose propose;
    void *search;
    jmp_buf reject;
    const char *reason;
} Context;

#define REQUIRE(p, msg) do { if (!(p)) { c->reason = (msg); longjmp(c->reject, 1); } } while (0)

/* Hashes index the DAG, never justify equality. SUM is a sorted list of
 * (opaque atom * coefficient), terminating in NUM. This canonicalizes
 * LEA, SHL, folded offsets and linear strength reductions modulo 2^64. */
static Id intern(Context *c, Id op, Id a, Id b, Word k) {
    Word h = (k ^ (k >> 32)) * 191 + a * 727u + b * 173u + op * 257u;
    for (;;) {
        Id *slot = &c->table[h++ % (2*NODES)];
        if (!*slot) {
            REQUIRE(c->count + 1 < NODES, "expression budget");
            *slot = ++c->count;
            c->node[*slot] = (Node){k, op, a, b};
            return *slot;
        }
        Node n = c->node[*slot];
        if (n.op == op && n.a == a && n.b == b && n.k == k) return *slot;
    }
}
static Id num(Context *c, Word k) { return intern(c, NUM, 0, 0, k); }
static Id atom(Context *c, Id op, Id a, Id b, Word k) {
    return intern(c, SUM, intern(c, op, a, b, k), c->zero, 1);
}
static Id fresh(Context *c) { return atom(c, VAR, 0, 0, ++c->serial); }
static Id plus(Context *c, Id a, Id b) {
    if (a == c->zero) return b;
    if (b == c->zero) return a;
    Node l = c->node[a], r = c->node[b];
    if (l.op == NUM && r.op == NUM) return num(c, l.k + r.k);
    if (l.op == NUM || (r.op == SUM && l.a > r.a)) return plus(c, b, a);
    if (r.op == NUM || l.a < r.a) return intern(c, SUM, l.a, plus(c, l.b, b), l.k);
    Id tail = plus(c, l.b, r.b);
    return l.k + r.k ? intern(c, SUM, l.a, tail, l.k + r.k) : tail;
}
static Id scale(Context *c, Id a, Word k) {
    if (k == 1) return a;
    if (!k) return c->zero;
    Node n = c->node[a];
    if (n.op == NUM) return num(c, n.k * k);
    Id tail = scale(c, n.b, k);
    return n.k * k != 0 ? intern(c, SUM, n.a, tail, n.k * k) : tail;
}
static Id binary(Context *c, Id op, Id a, Id b) {
    Node l = c->node[a], r = c->node[b];
    if (op == EQ) {
        Id pos = plus(c,a,scale(c,b,-1));
        Id neg = scale(c,pos,-1);
        return atom(c, EQ, pos < neg ? pos : neg, c->zero, 0);
    }
    if (op == PRODUCT && l.op == NUM) return scale(c, b, l.k);
    if (op == PRODUCT && r.op == NUM) return scale(c, a, r.k);
    if (l.op == NUM && r.op == NUM) {
        if (op == AND) return num(c, l.k & r.k);
        if (op == OR) return num(c, l.k | r.k);
        if (op == XOR) return num(c, l.k ^ r.k);
        if (op == SHR) return num(c, l.k >> (r.k & 63));
    }
    if (op == SHR && b == c->zero) return a;
    if (a == b && (op == AND || op == OR)) return a;
    if (a == b && op == XOR) return c->zero;
    if (op != SHR && op != LT && a > b) return atom(c, op, b, a, 0);
    return atom(c, op, a, b, 0);
}
static Id shift(Context *c, Id a, int right, Word k) {
    k &= 63;
    return right ? binary(c, SHR, a, num(c, k)) : scale(c, a, (Word)1 << k);
}
/* A low-word projection may be removed under another projection of
 * the same width across modular addition, but never across compares. */
static Id strip(Context *c, Id a, unsigned bits) {
    Node t = c->node[a];
    if (t.op == SUM && t.k == 1 && t.b == c->zero) {
        Node op = c->node[t.a];
        if (op.op == TRUNC && op.k == bits) return op.a;
    }
    return a;
}
static Id narrow(Context *c, Id a, unsigned bits) {
    if (bits == 64) return a;
    Node n = c->node[a];
    if (n.op == NUM) return num(c,n.k & (((Word)1 << bits)-1));
    if (strip(c,a,bits) != a) return a;
    return atom(c,TRUNC,a,0,bits);
}
static Id word32(Context *c, unsigned op, Id a, Id b, unsigned k) {
    if (op == TV_ADD32)
        return narrow(c,plus(c,strip(c,a,32),strip(c,b,32)),32);
    a = narrow(c,a,32);
    if (op == TV_NOT32) return narrow(c,atom(c,INVERT,a,0,0),32);
    if (op == TV_ROR32) return narrow(c,atom(c,ROT,a,0,k & 31),32);
    REQUIRE(op == TV_AND32 || op == TV_XOR32, "word op");
    return narrow(c,binary(c,op == TV_AND32 ? AND : XOR,a,narrow(c,b,32)),32);
}
static Id sign_bit(Context *c, Id a) { return atom(c, SIGN, a, 0, 0); }
static Id known(Context *c, Id v) {
    REQUIRE(v, "unrelated register, slot or flag");
    return v;
}

enum EventKind { NONE, ENTER, READ, WRITE, CALL, BRANCH, HEADER, BACK, RETURN };
typedef struct {
    enum EventKind kind;
    size_t pc;
    Word target;
    Id a, b;
    int invert;
    unsigned bits;
} Event;

/* Loads and calls are universal inputs. Matching an identical ordered trace
 * of addresses, written words and calls preserves arbitrary aliasing. */
static Event mir_step(Context *c, Mir *m, Id input) {
    Id *r = m->reg;
    for (;;) {
        REQUIRE(++c->steps <= STEPS && m->pc < c->mir.count, "MIR control flow");
        Event e = {.pc = m->pc};
        TvOp i = c->mir.ops[m->pc++];
        REQUIRE(i.dst < TV_REGS && i.a < TV_REGS && i.b < TV_REGS &&
                (i.op == TV_LINK || i.c < TV_REGS) && i.d < TV_REGS, "MIR register");
        Id a = r[i.a], b = r[i.b];
        e.target = i.imm;
        switch (i.op) {
        case TV_IMM: r[i.dst] = num(c, i.imm); break;
        case TV_ADD: r[i.dst] = plus(c, known(c,a), known(c,b)); break;
        case TV_SUB: r[i.dst] = plus(c, known(c,a), scale(c, known(c,b), -1)); break;
        case TV_MUL: r[i.dst] = binary(c, PRODUCT, known(c,a), known(c,b)); break;
        case TV_AND: r[i.dst] = binary(c, AND, known(c,a), known(c,b)); break;
        case TV_OR:  r[i.dst] = binary(c, OR, known(c,a), known(c,b)); break;
        case TV_XOR: r[i.dst] = binary(c, XOR, known(c,a), known(c,b)); break;
        case TV_SHL: case TV_SHR:
            r[i.dst] = shift(c, known(c,a), i.op == TV_SHR, i.imm); break;
        case TV_ADD32: case TV_AND32: case TV_XOR32:
            r[i.dst] = word32(c,i.op,known(c,a),known(c,b),0); break;
        case TV_NOT32: case TV_ROR32:
            r[i.dst] = word32(c,i.op,known(c,a),0,i.imm); break;
        case TV_LOAD: case TV_LOAD8: case TV_LOAD32:
            e.bits = i.op == TV_LOAD ? 64 : i.op == TV_LOAD32 ? 32 : 8;
            e.kind = READ; e.a = known(c,a); r[i.dst] = narrow(c,input,e.bits); return e;
        case TV_STORE: case TV_STORE8: case TV_STORE32:
            e.bits = i.op == TV_STORE ? 64 : i.op == TV_STORE32 ? 32 : 8;
            e.kind = WRITE; e.a = known(c,a); e.b = narrow(c,known(c,b),e.bits); return e;
        case TV_CALL:
            e.kind = CALL; return e; /* arguments still live for matching */
        case TV_BEQ: case TV_BNE: case TV_BLT: case TV_BGE:
            e.kind = BRANCH; e.invert = i.op == TV_BNE || i.op == TV_BGE;
            if (c->node[known(c,a)].op == NUM && c->node[known(c,b)].op == NUM) {
                Word l = c->node[a].k, rvalue = c->node[b].k;
                int cond = (i.op == TV_BEQ || i.op == TV_BNE) ? l == rvalue : l < rvalue;
                if (cond != e.invert) m->pc = i.imm;
                break;
            }
            e.a = binary(c, (i.op == TV_BEQ || i.op == TV_BNE) ? EQ : LT,
                         known(c,a), known(c,b));
            return e;
        case TV_BNEG: e.kind = BRANCH; e.a = sign_bit(c, known(c,a)); return e;
        case TV_JMP: m->pc = i.imm; break;
        case TV_LOOP: e.kind = HEADER; return e;
        case TV_RET: e.kind = RETURN; e.a = known(c,a); return e;
        default: REQUIRE(0, "MIR opcode");
        }
    }
}

static unsigned byte(Context *c, X86 *x) {
    REQUIRE(x->pc < c->x.count, "truncated or out-of-range code");
    return c->x.bytes[x->pc++];
}
static Word disp(Context *c, X86 *x, unsigned n) {
    Word value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (Word)byte(c,x) << (8*i);
    Word sign = (Word)1 << (8*n - 1);
    return (value ^ sign) - sign;
}
static int nop(Context *c, X86 *x) {
    const uint8_t *p = c->x.bytes + x->pc;
    size_t n = c->x.count - x->pc, i = 0;
    if (n > 15) n = 15;
    while (i < n && p[i] == 0x66) ++i;
    if (i < n && p[i] == 0x90) { x->pc += i+1; return 1; }
    if (i < n && p[i] == 0x2e) ++i;
    if (i+3 > n || p[i] != 0x0f || p[i+1] != 0x1f) return 0;
    unsigned modrm = p[i+2];
    if (modrm != 0 && modrm != 0x40 && modrm != 0x44 &&
        modrm != 0x80 && modrm != 0x84) return 0;
    i += 3 + ((modrm & 4) != 0) + (modrm < 64 ? 0 : modrm < 128 ? 1 : 4);
    if (i > n) return 0;
    x->pc += i;
    return 1;
}

typedef struct {
    unsigned reg, rm;
    int memory;
    Id addr; /* 0 for a private stack access, then rm indexes loc */
} Operand;
static Operand modrm(Context *c, X86 *x, unsigned rex) {
    unsigned v = byte(c,x), mode = v >> 6;
    unsigned base = (v & 7) + (rex & 1)*8;
    Operand o = {.reg = ((v >> 3) & 7) + (rex & 4)*2, .rm = base};
    if (mode == 3) return o;
    o.memory = 1;
    Id index = c->zero;
    int indexed = 0;
    if ((base & 7) == 4) {
        unsigned sib = byte(c,x), r = ((sib >> 3) & 7) + (rex & 2)*4;
        base = (sib & 7) + (rex & 1)*8;
        if (r != SP) {
            index = scale(c, known(c,x->loc[r]), 1u << (sib >> 6));
            indexed = 1;
        }
    }
    REQUIRE(mode || (base & 7) != 5, "RIP-relative or no base");
    Word d = mode ? disp(c,x,mode == 1 ? 1 : 4) : 0;
    if (base == SP) {
        REQUIRE(!indexed && d % 8 == 0 && d < x->depth*8, "outside private frame");
        o.rm = GPRS + x->depth - 1 - (unsigned)(d/8);
    } else {
        o.addr = plus(c, known(c,x->loc[base]), plus(c,index,num(c,d)));
    }
    return o;
}
static Id read_operand(Context *c, X86 *x, Operand o, Event *e, Id input) {
    if (!o.addr) return known(c,x->loc[o.rm]);
    e->kind = READ; e->a = o.addr; e->bits = 64;
    return input;
}
static void flags(Context *c, X86 *x, Id result) {
    x->zf = binary(c, EQ, result, c->zero);
    x->sf = sign_bit(c, result);
    x->above = x->cf = 0; /* don't reason about carry unless explicitly modeled */
}
static void forget_flags(X86 *x) { x->above = x->cf = x->sf = x->zf = 0; }

/* op is the three-bit x86 ALU group number. */
static void alu(Context *c, X86 *x, unsigned op, unsigned dest, Id rhs) {
    Id a = known(c,x->loc[dest]), v = 0;
    switch (op) {
    case 0: v = plus(c,a,rhs); break;
    case 1: v = binary(c,OR,a,rhs); break;
    case 4: v = binary(c,AND,a,rhs); break;
    case 5: case 7: v = plus(c,a,scale(c,rhs,-1)); break;
    case 6: v = binary(c,XOR,a,rhs); break;
    default: REQUIRE(0, "unsupported ALU operation");
    }
    flags(c,x,v);
    if (op == 5 || op == 7) {
        x->cf = binary(c,LT,a,rhs);
        x->above = binary(c,LT,rhs,a);
        if (op == 7) x->zf = binary(c,EQ,a,rhs);
    }
    if (op != 7) x->loc[dest] = v;
}
static void adjust_stack(Context *c, X86 *x, unsigned op, Word bytes) {
    REQUIRE(bytes % 8 == 0 && bytes <= SLOTS*8, "stack adjustment");
    unsigned n = (unsigned)(bytes/8);
    if (op == 5) {
        REQUIRE(x->depth+n <= SLOTS, "frame limit");
        while (n--) x->loc[GPRS + x->depth++] = 0;
    } else {
        REQUIRE(op == 0 && x->depth >= n, "unbalanced stack");
        x->depth -= n;
    }
    forget_flags(x);
}
static void data_op(Context *c, X86 *x, unsigned rex, unsigned op, Event *e, Id input) {
    if (op == 0x0f) op = 0x100 | byte(c,x);
    Operand o = modrm(c,x,rex);
    Id *r = x->loc;
    if (op == 0x88 || op == 0x1b6) {
        REQUIRE(o.addr && o.reg != SP, "byte access must target a slice");
        e->a = o.addr; e->bits = 8;
        if (op == 0x88) {
            REQUIRE(rex || o.reg < 4, "high byte register");
            e->kind = WRITE; e->b = narrow(c,known(c,r[o.reg]),8);
        } else {
            e->kind = READ; r[o.reg] = narrow(c,input,8);
        }
        return;
    }
    if (!(rex & 8)) {
        REQUIRE(o.memory || o.rm != SP, "32-bit rsp");
        if (o.memory) {
            REQUIRE(o.addr && o.reg != SP, "narrow stack access");
            if (op == 0x8d) { r[o.reg] = narrow(c,o.addr,32); return; }
            e->bits = 32; e->a = o.addr;
            if (op == 0x8b) { e->kind = READ; r[o.reg] = narrow(c,input,32); }
            else {
                REQUIRE(op == 0x89, "unsupported narrow memory operation");
                e->kind = WRITE; e->b = narrow(c,known(c,r[o.reg]),32);
            }
        } else if (op == 0xc1 && o.reg < 2) {
            unsigned k = byte(c,x) & 31;
            r[o.rm] = word32(c,TV_ROR32,known(c,r[o.rm]),0,o.reg ? k : 32-k);
            forget_flags(x);
        } else if (op == 0xf7 && o.reg == 2) {
            r[o.rm] = word32(c,TV_NOT32,known(c,r[o.rm]),0,0);
        } else {
            REQUIRE(o.reg != SP, "32-bit rsp register");
            unsigned d = op & 2 ? o.reg : o.rm;
            unsigned src = op & 2 ? o.rm : o.reg;
            Id v = known(c,r[src]);
            if (op == 0x89 || op == 0x8b) r[d] = narrow(c,v,32);
            else {
                unsigned group = op & ~2u;
                REQUIRE(group == 1 || group == 0x21 || group == 0x31, "unsupported ALU32");
                unsigned kind = group == 1 ? TV_ADD32 : group == 0x21 ? TV_AND32 : TV_XOR32;
                r[d] = word32(c,kind,known(c,r[d]),v,0);
                forget_flags(x);
            }
        }
        return;
    }
    if (op == 0x89) {
        Id v = known(c,r[o.reg]);
        REQUIRE(o.memory || o.rm != SP, "write to rsp");
        if (o.addr) { e->kind = WRITE; e->a = o.addr; e->b = v; e->bits = 64; }
        else r[o.rm] = v;
    } else if (op == 0x81 || op == 0x83) {
        REQUIRE(!o.memory, "ALU memory destination");
        Word imm = disp(c,x,op == 0x83 ? 1 : 4);
        if (o.rm == SP) adjust_stack(c,x,o.reg,imm);
        else alu(c,x,o.reg,o.rm,num(c,imm));
    } else if (op == 0xc1 || op == 0xd1) {
        REQUIRE(!o.memory && (o.reg == 4 || o.reg == 5), "unsupported shift");
        unsigned k = op == 0xc1 ? byte(c,x) & 63 : 1;
        Id v = shift(c,known(c,r[o.rm]),o.reg == 5,k);
        r[o.rm] = v;
        if (k) flags(c,x,v);
    } else if (op == 0x8d) {
        REQUIRE(o.addr && o.reg != SP, "invalid or escaping LEA");
        r[o.reg] = o.addr;
    } else if (op < 0x40 && (op & 7) == 1) {
        REQUIRE(!o.memory, "ALU memory destination");
        alu(c,x,op >> 3,o.rm,known(c,r[o.reg]));
    } else {
        REQUIRE(o.reg != SP, "use of rsp");
        Id v = read_operand(c,x,o,e,input);
        if (op == 0x8b) r[o.reg] = v;
        else if (op == 0x1af) {
            r[o.reg] = binary(c,PRODUCT,known(c,r[o.reg]),v);
            forget_flags(x);
        } else if (op == 0x85) flags(c,x,binary(c,AND,known(c,r[o.reg]),v));
        else if (op < 0x40 && (op & 7) == 3) alu(c,x,op >> 3,o.reg,v);
        else REQUIRE(0, "unsupported REX.W instruction");
    }
}
static Event x86_step(Context *c, X86 *x, Id input) {
    REQUIRE(++c->steps <= STEPS && x->pc < c->x.count, "x86 control flow");
    ++x->steps;
    Event e = {.pc = x->pc};
    if (nop(c,x)) return e;
    unsigned op = byte(c,x);
    unsigned rex = 0;
    if (op >= 0x40 && op <= 0x4f) { rex = op; op = byte(c,x); }
    int near = !rex && op == 0x0f && x->pc < c->x.count && c->x.bytes[x->pc] >> 4 == 8;
    if (op >= 0x50 && op < 0x60) {
        unsigned r = (op & 7) + (rex & 1)*8;
        REQUIRE(r != SP, "push/pop");
        if (op < 0x58) {
            REQUIRE(x->depth < SLOTS, "push overflow");
            x->loc[GPRS + x->depth++] = known(c,x->loc[r]);
        } else {
            REQUIRE(x->depth, "pop outside frame");
            x->loc[r] = known(c,x->loc[GPRS + --x->depth]);
        }
    } else if (!near && (rex || op < 0x40 || op == 0x88 || op == 0x89 || op == 0x8b ||
                         op == 0x8d || op == 0xc1 || op == 0xf7)) {
        data_op(c,x,rex,op,&e,input);
    } else if (op == 0xc3) {
        REQUIRE(!x->depth, "unrestored rsp");
        for (unsigned j = 0; j < SAVED; ++j)
            REQUIRE(x->loc[saved[j]] == c->initial[j], "callee-saved register");
        e.kind = RETURN; e.a = known(c,x->loc[AX]);
    } else if (op == 0xe8) {
        REQUIRE(x->depth % 2, "misaligned call");
        Word delta = disp(c,x,4);
        e.kind = CALL; e.target = c->x.base + x->pc + delta;
        REQUIRE(e.target - c->x.base >= c->x.count, "internal call");
    } else if (op == 0xeb || op == 0xe9) {
        Word delta = disp(c,x,op == 0xeb ? 1 : 4);
        x->pc += delta;
    } else {
        if (near) op = byte(c,x);
        REQUIRE((op >> 4) == (near ? 8u : 7u), "unsupported opcode");
        Word delta = disp(c,x,near ? 4 : 1);
        e.kind = BRANCH; e.target = x->pc + delta; e.invert = op & 1;
        switch (op & 14) {
        case 2: e.a = known(c,x->cf); break;
        case 4: e.a = known(c,x->zf); break;
        case 6: e.a = known(c,x->above); e.invert ^= 1; break;
        case 8: e.a = known(c,x->sf); break;
        default: REQUIRE(0, "unsupported condition");
        }
    }
    REQUIRE(8u*(x->depth + (e.kind == CALL)) <= c->budget, "stack budget");
    return e;
}

/* The wire proof is a preorder list of (event, MIR pc, x86 pc), ULEB
 * encoded except for a header's little-endian u16 x86 pc. Branches add
 * a polarity byte; headers add depth then one location per live/saved word.
 * Replay never guesses a PC or a location. */
static unsigned octet(Context *c, unsigned hint) {
    if (c->in) {
        REQUIRE(c->cursor < c->in->size, "short proof");
        return c->in->bytes[c->cursor++];
    }
    REQUIRE(c->cursor < sizeof c->out->bytes && hint < 256, "proof capacity");
    c->out->bytes[c->cursor++] = (uint8_t)hint;
    return hint;
}
static void match(Context *c, size_t value) {
    do {
        unsigned b = (value & 127) | (value > 127 ? 128 : 0);
        REQUIRE(octet(c,b) == b, "proof event mismatch");
        value >>= 7;
    } while (value);
}
static void record(Context *c, enum EventKind kind, size_t mp, size_t xp) {
    match(c,kind); match(c,mp); match(c,xp);
}

static Id equation(Context *c, Mir *m, TvOp pin) {
    Id value = known(c,m->reg[pin.a]);
    if (pin.c) {
        Word coefficient = pin.c < 128 ? pin.c : (Word)pin.c-256;
        value = plus(c,value,scale(c,known(c,m->reg[pin.b]),coefficient));
    }
    return plus(c,value,num(c,pin.imm));
}

/* A cut is keyed by MIR PC, not a loop nesting level. Every incoming
 * edge re-establishes its complete relation. At first visit, generalize
 * exactly its live MIR registers; populate only the pinned x86 locations
 * and the six saved words. All unmentioned flags and slots become unknown. */
static int header(Context *c, Mir *m, X86 *x, Event e) {
    unsigned index = 0;
    while (index < c->cuts && c->cut[index].mp != e.pc) ++index;
    REQUIRE(index < CUTS, "cut budget");
    Invariant *h = c->cut + index;
    int first = index == c->cuts;
    if (first) {
        ++c->cuts;
        h->mp = e.pc;
        match(c,HEADER); match(c,e.pc);
        if (c->in) {
            h->xp = octet(c,0);
            h->xp |= octet(c,0) << 8;
        } else {
            h->xp = c->propose(c->search,x->pc,NULL,0,0);
            octet(c,h->xp & 255); octet(c,h->xp >> 8);
        }
    } else record(c,BACK,e.pc,h->xp);
    REQUIRE(h->xp < c->x.count && e.target < (1u << TV_REGS), "invalid cut");
    while (x->pc != h->xp)
        REQUIRE(x86_step(c,x,0).kind == NONE, "event before loop header");
    if (first) { h->depth = x->depth; match(c,h->depth); }
    REQUIRE(first || x->steps, "stuttering loop");
    REQUIRE(h->depth == x->depth, "stack depth changed on back edge");

    unsigned n = 0, live = (unsigned)e.target;
    TvOp pins[TV_REGS];
    for (unsigned j = 0; j < TV_REGS; ++j)
        if (live >> j & 1) pins[n++] = (TvOp){.a=j};
    while (m->pc < c->mir.count && c->mir.ops[m->pc].op == TV_LINK) {
        TvOp pin = c->mir.ops[m->pc++];
        REQUIRE(pin.a < TV_REGS && pin.b < TV_REGS && n < TV_REGS, "invalid link");
        pins[n++] = pin;
        live |= 1u << pin.a;
        if (pin.c) live |= 1u << pin.b;
    }
    Mir arbitrary = {.pc=m->pc};
    X86 related = {.pc=x->pc, .depth=x->depth};
    if (first) for (unsigned j = 0; j < TV_REGS; ++j)
        if (live >> j & 1) arbitrary.reg[j] = fresh(c);
    for (unsigned j = 0; j < n+SAVED; ++j) {
        Id v = j < n ? equation(c,m,pins[j]) : c->initial[j-n];
        if (first) {
            unsigned guess = c->in ? 0 : c->propose(c->search,x->pc,x->loc,GPRS+x->depth,v);
            REQUIRE(guess < GPRS+x->depth, "missing live location");
            h->loc[j] = octet(c,guess);
        }
        unsigned l = h->loc[j];
        REQUIRE(l < GPRS+x->depth && l != SP && x->loc[l] == v, "loop relation");
        if (first) {
            REQUIRE(!related.loc[l], "duplicate witness");
            related.loc[l] = j < n ? equation(c,&arbitrary,pins[j]) : v;
        }
    }
    if (first) { *m = arbitrary; *x = related; }
    return first;
}
static void call(Context *c, Mir *m, X86 *x, size_t pc, Id input) {
    TvOp i = c->mir.ops[pc];
    const uint8_t src[] = { i.a, i.b, i.c, i.d };
    for (unsigned j = 0; j < 4; ++j)
        REQUIRE(known(c,m->reg[src[j]]) == x->loc[args[j]], "call argument");
    for (unsigned j = 0; j < GPRS; ++j) {
        unsigned k = 0;
        while (k < SAVED && saved[k] != j) ++k;
        if (k == SAVED) x->loc[j] = 0;
    }
    forget_flags(x);
    m->reg[i.dst] = x->loc[AX] = input;
}
static void simulate(Context *c, Mir m, X86 x, unsigned depth) {
    REQUIRE(depth <= PATH_DEPTH, "branch depth");
    for (;;) {
        Id input = fresh(c);
        Event a = mir_step(c,&m,input);
        if (a.kind == HEADER) {
            if (!header(c,&m,&x,a)) return;
            continue;
        }
        Event b;
        do { b = x86_step(c,&x,input); } while (b.kind == NONE);
        REQUIRE(a.kind == b.kind && a.bits == b.bits && a.a == b.a && a.b == b.b, "event or value mismatch");
        record(c,a.kind,a.pc,b.pc);
        if (a.kind == CALL) {
            REQUIRE(a.target == b.target, "call target");
            call(c,&m,&x,a.pc,input);
        } else if (a.kind == BRANCH) {
            int flip = a.invert != b.invert;
            match(c,flip);
            X86 fall = x;
            if (flip) fall.pc = b.target;
            else x.pc = b.target;
            Mir taken = m;
            taken.pc = a.target;
            simulate(c,taken,x,depth+1);
            simulate(c,m,fall,depth+1);
            return;
        } else if (a.kind == RETURN) return;
    }
}
static const char *run(Context *c) {
    if (setjmp(c->reject)) return c->reason;
    REQUIRE(c->mir.ops && c->x.bytes && c->mir.count && c->x.count &&
            c->mir.count <= UINT16_MAX && c->x.count <= UINT16_MAX &&
            c->x.base <= UINT64_MAX - c->x.count, "invalid input");
    /* Only allocated node IDs are reachable from the zeroed hash table. */
    Node node[NODES];
    c->node = node;
    node[0] = (Node){0};
    Mir m = {0};
    X86 x = {0};
    c->zero = num(c,0);
    for (unsigned j = 0; j < SAVED; ++j) c->initial[j] = x.loc[saved[j]] = fresh(c);
    for (unsigned j = 0; j < 4; ++j) m.reg[j] = x.loc[args[j]] = fresh(c);
    record(c,ENTER,0,0);
    simulate(c,m,x,0);
    if (c->in) REQUIRE(c->cursor == c->in->size, "trailing proof bytes");
    if (c->out) c->out->size = c->cursor;
    return NULL;
}
const char *tv_walk(TvMir mir, TvCode code, const TvCert *in, TvCert *out,
                    Propose propose, void *search, uint64_t budget) {
    Context c = {.mir=mir, .x=code, .in=in, .out=out, .propose=propose, .search=search, .budget=budget};
    return run(&c);
}
const char *tv_check(TvMir mir, TvCode code, const TvCert *in) {
    if (!in || in->size > sizeof in->bytes) return "invalid certificate";
    return tv_walk(mir,code,in,NULL,NULL,NULL,8*TV_SLOTS);
}

int tv_separate(uint64_t rsp, uint64_t stack, const TvSlice *caps, size_t n) {
    if ((rsp & 15) != 8 || rsp < stack ||
        rsp > UINT64_MAX-8 || (n && !caps)) return 0;
    for (size_t i = 0; i < n; ++i) {
        TvSlice x = caps[i];
        if (!x.size) continue;
        if (x.base > UINT64_MAX-x.size ||
            (x.base < rsp+8 && rsp-stack < x.base+x.size)) return 0;
        for (size_t j = 0; j < i; ++j) {
            TvSlice y = caps[j];
            if (y.size && (x.writable || y.writable) &&
                x.base < y.base+y.size && y.base < x.base+x.size) return 0;
        }
    }
    return 1;
}

const char *tv_check_entry(TvMir mir, TvCode code, const TvCert *in, TvEntry entry) {
    if (!in || in->size > sizeof in->bytes) return "invalid certificate";
    if (!tv_separate(entry.rsp,entry.stack,entry.caps,entry.count)) return "caps overlap";
    return tv_walk(mir,code,in,NULL,NULL,NULL,entry.stack);
}
