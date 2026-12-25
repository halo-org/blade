#include "model.h"
#include <string.h>

/* Values are bit vectors; no signed C overflow, shifts by width, or native
 * unaligned loads. A comparison, branch or i32 operation always sees u32. */
static Status integer(unsigned op, Value *stack, unsigned *sp) {
    bool cmp = op <= 0x5a;
    unsigned w = op < (cmp ? 0x50 : 0x79) ? 32 : 64;
    uint64_t sign = UINT64_C(1) << (w-1), mask = sign | (sign-1);
    unsigned k = op - (cmp ? (w==32 ? 0x45 : 0x50) : (w==32 ? 0x67 : 0x79));
    uint64_t b = stack[--*sp].lo, a = k < (cmp ? 1u : 3u) ? 0 : stack[--*sp].lo;
    unsigned n = b & (w-1), rev = (-n) & (w-1);
    uint64_t v = 0;
    if (cmp) {
        uint64_t x = a ^ sign, y = b ^ sign;
        switch (k) {
        case 0: v = !b; break;
        case 1: v = a == b; break;
        case 2: v = a != b; break;
        case 3: v = x < y; break;
        case 4: v = a < b; break;
        case 5: v = x > y; break;
        case 6: v = a > b; break;
        case 7: v = x <= y; break;
        case 8: v = a <= b; break;
        case 9: v = x >= y; break;
        case 10: v = a >= b; break;
        }
    } else switch (k) {
    case 0: while (v < w && !(b & (sign >> v))) { ++v; } break;
    case 1: while (v < w && !((b >> v) & 1)) ++v; break;
    case 2: for (; b; b &= b-1) { ++v; } break;
    case 3: v = a+b; break;
    case 4: v = a-b; break;
    case 5: v = a*b; break;
    case 6: case 8: {
        if (!b) return DIV_ZERO;
        if (k == 6 && a == sign && b == mask) return OVERFLOW;
        uint64_t x = a & sign ? -a & mask : a;
        uint64_t y = b & sign ? -b & mask : b;
        v = k == 6 ? x/y : x%y;
        if ((k == 6 ? a^b : a) & sign) v = -v;
        break;
    }
    case 7: case 9:
        if (!b) return DIV_ZERO;
        v = k == 7 ? a/b : a%b;
        break;
    case 10: v = a & b; break;
    case 11: v = a | b; break;
    case 12: v = a ^ b; break;
    case 13: v = a << n; break;
    case 14: v = (a >> n) | (a & sign ? ~(mask >> n) : 0); break;
    case 15: v = a >> n; break;
    case 16: v = (a << n) | (a >> rev); break;
    case 17: v = (a >> n) | (a << rev); break;
    }
    stack[(*sp)++] = (Value){v & mask,0};
    return OK;
}

static uint32_t lane(Value v, unsigned j) {
    return (uint32_t)((j < 2 ? v.lo : v.hi) >> ((j%2)*32));
}

static Value vector(unsigned op, Value x, Value y) {
    Value v = {0};
    for (unsigned j=0; j<4; ++j) {
        uint32_t a = lane(x,j), b = lane(y,j), z;
        switch (op-SIMD) {
        case 17: z = (uint32_t)x.lo; break;
        case 77: z = ~a; break;
        case 78: z = a & b; break;
        case 80: z = a | b; break;
        case 81: z = a ^ b; break;
        case 174: z = a+b; break;
        case 177: z = a-b; break;
        default: z = a*b; break;
        }
        uint64_t bits = (uint64_t)z << ((j%2)*32);
        if (j<2) v.lo |= bits;
        else v.hi |= bits;
    }
    return v;
}

typedef struct { uint8_t mem[PAGE]; unsigned fuel; } Machine;

static Status memory(const Module *m, Machine *s, const Instr *i, Value *stack, unsigned *sp) {
    bool store = i->op >= 0x36 && i->op != SIMD;
    Value v = store ? stack[--*sp] : (Value){0};
    /* Effective addresses use 33 bits. Check the whole access before writing. */
    uint64_t addr = stack[--*sp].lo + i->imm;
    unsigned n = i->width;
    if (addr + n > m->bytes) return OOB;
    for (unsigned j=0; j<n; ++j) {
        uint64_t *half = j < 8 ? &v.lo : &v.hi;
        unsigned shift = 8*(j%8);
        if (store) s->mem[addr+j] = (uint8_t)(*half >> shift);
        else *half |= (uint64_t)s->mem[addr+j] << shift;
    }
    if (!store) {
        if (i->sign_extend && (v.lo >> (n*8-1))) v.lo |= UINT64_MAX << (n*8);
        if (i->result == I32) v.lo = (uint32_t)v.lo;
        stack[(*sp)++] = v;
    }
    return OK;
}

/* Each iteration advances one validated instruction. Locals and operand
 * stacks belong to the activation; memory and fuel are shared across calls. */
static Status run(const Module *m, Machine *s, const Function *f, unsigned depth,
                  const Value *args, Value *result) {
    if (depth >= CALLS) return LIMIT;
    Value local[LOCALS] = {0}, st[STACK];
    for (unsigned a=0; a<f->sig.n; ++a) {
        local[a] = args[a];
        if (f->sig.arg[a] == I32) local[a].lo = (uint32_t)local[a].lo;
    }
    unsigned sp = 0, pc = 1;
    while (pc < f->n) {
        if (!s->fuel) return LIMIT;
        s->fuel--;
        const Instr *i = &f->code[pc++];
        unsigned op = i->op;
        switch (op) {
        case UNREACH: return UNREACHABLE;
        case NOP: case BLOCK: case LOOP: case END: break;
        case IF:
            if (!st[--sp].lo) pc = (i->alt ? i->alt : i->end) + 1;
            break;
        case ELSE: pc = i->end + 1; break;
        case BR: case BR_IF: case BR_TABLE: case RET: {
            if (op == BR_IF && !st[--sp].lo) break;
            unsigned index = op == BR_TABLE ? (unsigned)st[--sp].lo : 0;
            unsigned target = i->target[index < i->imm ? index : i->imm];
            const Instr *dest = &f->code[target];
            if (dest->op == LOOP) {
                sp = dest->base;
                pc = target + 1;
            } else {
                if (dest->result != VOID) st[dest->base] = st[sp-1];
                sp = dest->base + (dest->result != VOID);
                pc = dest->end + 1;
            }
            break;
        }
        case CALL: {
            const Function *g = &m->fn[i->imm];
            sp -= g->sig.n;
            Value out;
            Status status = run(m,s,g,depth+1,st+sp,&out);
            if (status != OK) return status;
            if (g->sig.result != VOID) st[sp++] = out;
            break;
        }
        case DROP: --sp; break;
        case SELECT:
            sp -= 3;
            if (!st[sp+2].lo) st[sp] = st[sp+1];
            sp++;
            break;
        case GET: st[sp++] = local[i->imm]; break;
        case SET: local[i->imm] = st[--sp]; break;
        case TEE: local[i->imm] = st[sp-1]; break;
        case CONST: case CONST64: case SIMD+12: st[sp++] = i->k; break;
        case 0xa7: st[sp-1].lo = (uint32_t)st[sp-1].lo; break;
        case 0xac: if (st[sp-1].lo >> 31) st[sp-1].lo |= UINT64_MAX << 32; break;
        case 0xad: break;
        case SIMD+27: st[sp-1] = (Value){lane(st[sp-1],i->imm),0}; break;
        case SIMD+17: case SIMD+77:
            st[sp-1] = vector(op,st[sp-1],(Value){0});
            break;
        default:
            if ((op>=0x28 && op<=0x3e) || op==SIMD || op==SIMD+11) {
                Status status = memory(m,s,i,st,&sp);
                if (status != OK) return status;
            } else if (op >= SIMD) {
                --sp;
                st[sp-1] = vector(op,st[sp-1],st[sp]);
            } else {
                Status status = integer(op,st,&sp);
                if (status != OK) return status;
            }
        }
    }
    if (f->sig.result != VOID) *result = st[0];
    return OK;
}

Status execute(const Module *m, const Value *args, Value *out) {
    Machine s;
    s.fuel = FUEL;
    memset(s.mem,0,m->bytes);
    return run(m,&s,&m->fn[m->entry],0,args,out);
}
