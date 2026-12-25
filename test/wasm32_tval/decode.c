#include "model.h"
#include <string.h>

#define CHECK(x) do { if (!(x)) return false; } while (0)

typedef struct { const uint8_t *p, *end; bool bad; } Reader;

static unsigned byte(Reader *r) {
    if (r->p == r->end) { r->bad = true; return 0; }
    return *r->p++;
}

/* Unused bits in the last group must be copies of the sign, or all zero
 * for u32. Non-minimal encodings within the width limit are legal. */
static uint64_t leb(Reader *r, unsigned bits, bool sign) {
    uint64_t v = 0;
    for (unsigned shift = 0; shift < bits; shift += 7) {
        unsigned b = byte(r), left = bits - shift;
        if (left < 7) {
            unsigned high = 128 - (1u << (left - sign));
            unsigned pad = b & high;
            if (pad && (!sign || pad != high)) r->bad = true;
        }
        v |= (uint64_t)(b & 127) << shift;
        if (b < 128) {
            if (sign && (b & 64) && shift + 7 < 64) v |= UINT64_MAX << (shift + 7);
            return bits == 32 ? (uint32_t)v : v;
        }
    }
    r->bad = true;
    return 0;
}

static unsigned u32(Reader *r) { return (unsigned)leb(r, 32, false); }
static bool word(unsigned t) { return t == I32 || t == I64 || t == V128; }

typedef struct { unsigned start; bool dead; } Frame;
typedef struct {
    Function *f;
    unsigned sp, stack[STACK], depth;
    Frame frames[LABELS];
} Types;

static Frame *top(Types *s) { return &s->frames[s->depth-1]; }
static Instr *opener(Types *s) { return &s->f->code[top(s)->start]; }
static unsigned arity(Instr *label) { return label->op == LOOP ? VOID : label->result; }

static bool push(Types *s, unsigned t) {
    if (t != VOID) {
        CHECK(s->sp < STACK);
        s->stack[s->sp++] = t;
    }
    return true;
}

static unsigned take(Types *s) {
    if (s->sp > opener(s)->base) return s->stack[--s->sp];
    return top(s)->dead ? ANY : VOID;
}

static bool pop(Types *s, unsigned type) {
    if (type == VOID) return true;
    unsigned t = take(s);
    return t == type || t == ANY;
}

static void dead(Types *s) {
    s->sp = opener(s)->base;
    top(s)->dead = true;
}

/* A function body includes local declarations and the final end. */
bool body(Module *m, unsigned index, const uint8_t *p, size_t len) {
    CHECK(index < m->n && m->n <= FUNCS);
    Function *f = &m->fn[index];
    Reader r = {p, p+len, false};
    CHECK(f->sig.n <= ARGS);
    f->nlocals = f->sig.n;
    memcpy(f->locals, f->sig.arg, f->sig.n * sizeof(unsigned));
    unsigned groups = u32(&r);
    CHECK(groups <= LOCALS);
    while (groups--) {
        unsigned count = u32(&r), type = byte(&r);
        CHECK(word(type) && count <= LOCALS - f->nlocals);
        while (count--) f->locals[f->nlocals++] = type;
    }
    Types s = {.f=f, .depth=1};
    f->n = 1;
    f->code[0] = (Instr){.op=BLOCK, .result=f->sig.result};
    while (s.depth && !r.bad) {
        CHECK(f->n < OPS && r.p < r.end);
        unsigned pc = f->n++, op = byte(&r);
        Instr *i = &f->code[pc], *frame = opener(&s);
        if (op == 0xfd) {
            unsigned sub = u32(&r);
            CHECK(sub < 256);
            op = SIMD + sub;
        }
        *i = (Instr){.op=op};
        if (op == NOP) continue;
        if (op == UNREACH) {
            dead(&s);
        } else if (op == BLOCK || op == LOOP || op == IF) {
            CHECK(s.depth < LABELS && (op != IF || pop(&s, I32)));
            i->base = s.sp;
            i->result = byte(&r);
            CHECK(word(i->result) || i->result == VOID);
            s.frames[s.depth++] = (Frame){pc,false};
        } else if (op == ELSE || op == END) {
            CHECK(pop(&s, frame->result) && s.sp == frame->base);
            if (op == ELSE) {
                CHECK(frame->op == IF && !frame->alt);
                frame->alt = pc;
                top(&s)->dead = false;
            } else {
                CHECK(frame->op != IF || frame->alt || frame->result == VOID);
                frame->end = pc;
                if (frame->alt) f->code[frame->alt].end = pc;
                s.depth--;
                CHECK(push(&s, frame->result));
            }
        } else if (op >= BR && op <= RET) {
            if (op == BR_IF || op == BR_TABLE) CHECK(pop(&s, I32));
            if (op == BR_TABLE) i->imm = u32(&r);
            CHECK(i->imm <= TABLE);
            unsigned type = VOID;
            for (unsigned j=0; j<=i->imm; ++j) {
                unsigned d = op == RET ? s.depth-1 : u32(&r);
                CHECK(d < s.depth);
                unsigned k = s.frames[s.depth-1-d].start;
                i->target[j] = k;
                unsigned t = arity(&f->code[k]);
                CHECK(!j || type == t);
                type = t;
            }
            CHECK(pop(&s, type));
            if (op == BR_IF) CHECK(push(&s, type));
            else dead(&s);
        } else if (op == CALL) {
            i->imm = u32(&r);
            CHECK(i->imm < m->n);
            Type *t = &m->fn[i->imm].sig;
            CHECK(t->n <= ARGS);
            for (unsigned j=t->n; j; --j) CHECK(pop(&s, t->arg[j-1]));
            CHECK(push(&s, t->result));
        } else if (op == DROP) {
            CHECK(take(&s) != VOID);
        } else if (op == SELECT) {
            CHECK(pop(&s, I32));
            unsigned a = take(&s), b = take(&s);
            CHECK(a != VOID && b != VOID && (a == b || !a || !b));
            CHECK(push(&s, a ? a : b));
        } else if (op >= GET && op <= TEE) {
            i->imm = u32(&r);
            CHECK(i->imm < f->nlocals);
            unsigned t = f->locals[i->imm];
            CHECK((op == GET || pop(&s,t)) && (op == SET || push(&s,t)));
        } else if (op == CONST || op == CONST64) {
            i->k.lo = leb(&r, op == CONST ? 32 : 64, true);
            CHECK(push(&s,op == CONST ? I32 : I64));
        } else if ((op >= 0x28 && op <= 0x3e) || op == SIMD || op == SIMD+11) {
            /* Natural width, value type and signed extension for integer loads/stores. */
            static const unsigned alignment[] = {2,3,0,0,0,0,1,1,0,0,1,1,2,2,2,3,0,0,0,1,0,1,2};
            CHECK(m->memory && op != 0x2a && op != 0x2b && op != 0x38 && op != 0x39);
            unsigned align = op >= SIMD ? 4 : alignment[op-0x28];
            CHECK(u32(&r) <= align);
            i->imm = u32(&r);
            i->width = 1u << align;
            i->sign_extend = op >= 0x2c && op <= 0x35 && !(op & 1);
            bool store = op >= 0x36 && op != SIMD;
            bool wide = op == 0x29 || (op>=0x30 && op<=0x35) || op == 0x37 || op>=0x3c;
            i->result = op >= SIMD ? V128 : wide ? I64 : I32;
            CHECK((!store || pop(&s,i->result)) && pop(&s,I32));
            CHECK(store || push(&s,i->result));
        } else if ((op>=0x45 && op<=0x5a) || (op>=0x67 && op<=0x8a)) {
            bool cmp = op <= 0x5a;
            unsigned t = op < (cmp ? 0x50 : 0x79) ? I32 : I64;
            bool unary = cmp ? op == 0x45 || op == 0x50 : op<0x6a || (op>=0x79 && op<0x7c);
            CHECK(pop(&s,t) && (unary || pop(&s,t)) && push(&s,cmp ? I32 : t));
        } else if (op == 0xa7 || op == 0xac || op == 0xad) {
            CHECK(pop(&s,op == 0xa7 ? I64 : I32) && push(&s,op == 0xa7 ? I32 : I64));
        } else if (op == SIMD+12) {
            for (unsigned j=0; j<8; ++j) i->k.lo |= (uint64_t)byte(&r) << (8*j);
            for (unsigned j=0; j<8; ++j) i->k.hi |= (uint64_t)byte(&r) << (8*j);
            CHECK(push(&s,V128));
        } else if (op == SIMD+17) {
            CHECK(pop(&s,I32) && push(&s,V128));
        } else if (op == SIMD+27) {
            i->imm = byte(&r);
            CHECK(i->imm < 4 && pop(&s,V128) && push(&s,I32));
        } else if (op == SIMD+77 || op == SIMD+78 || op == SIMD+80 || op == SIMD+81
                   || op == SIMD+174 || op == SIMD+177 || op == SIMD+181) {
            CHECK(pop(&s,V128) && (op == SIMD+77 || pop(&s,V128)) && push(&s,V128));
        } else return false;
    }
    return !r.bad && r.p == r.end;
}

bool decode(Module *m, const uint8_t *p, size_t n) {
    CHECK(n >= 8 && !memcmp(p,"\0asm\1\0\0\0",8));
    Reader all = {p+8,p+n,false};
    unsigned ntypes = 0, last = 0;
    Type sig[FUNCS] = {0};
    m->n = m->bytes = 0;
    m->memory = false;
    m->entry = FUNCS;
    while (all.p < all.end) {
        unsigned section = byte(&all), len = u32(&all);
        CHECK(section > last && !all.bad && len <= (size_t)(all.end-all.p));
        last = section;
        Reader r = {all.p,all.p+len,false};
        all.p += len;
        unsigned count = u32(&r);
CHECK(count <= FUNCS || (section==7 && count==2));
        if (section == 1) {
            ntypes = count;
            for (unsigned j=0; j<count; ++j) {
                CHECK(byte(&r) == 0x60);
                sig[j].n = u32(&r);
                CHECK(sig[j].n <= ARGS);
                for (unsigned k=0; k<sig[j].n; ++k) {
                    sig[j].arg[k] = byte(&r);
                    CHECK(word(sig[j].arg[k]));
                }
                unsigned out = u32(&r);
                CHECK(out <= 1);
                sig[j].result = out ? byte(&r) : VOID;
                CHECK(!out || word(sig[j].result));
            }
        } else if (section == 3) {
            m->n = count;
            for (unsigned j=0; j<count; ++j) {
                unsigned id = u32(&r);
                CHECK(id < ntypes);
                m->fn[j].sig = sig[id];
            }
        } else if (section == 5) {
            CHECK(count == 1);
            unsigned flag = byte(&r), pages = u32(&r);
            CHECK(flag <= 1 && pages <= 1);
            if (flag) {
                unsigned max = u32(&r);
                CHECK(max >= pages && max <= 65536);
            }
            m->memory = true;
            m->bytes = pages * PAGE;
        } else if (section == 7) {
            CHECK((count == 1 || count == 2) && u32(&r) == 3 && r.end-r.p >= 3 && !memcmp(r.p,"run",3));
            r.p += 3;
            CHECK(byte(&r) == 0);
            m->entry = u32(&r);
            CHECK(m->entry < m->n);
            if (count == 2) {
                CHECK(m->memory && u32(&r)==6 && r.end-r.p>=6 && !memcmp(r.p,"memory",6));
                r.p+=6;
                CHECK(byte(&r)==2 && u32(&r)==0);
            }
        } else if (section == 10) {
            CHECK(count == m->n);
            for (unsigned j=0; j<count; ++j) {
                unsigned size = u32(&r);
                CHECK(!r.bad && size <= (size_t)(r.end-r.p));
                CHECK(body(m,j,r.p,size));
                r.p += size;
            }
        } else return false;
        CHECK(!r.bad && r.p == r.end);
    }
    return last == 10 && m->entry < m->n;
}
