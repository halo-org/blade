#include "mir.h"

#include <string.h>

/* Independent target: two-address register code with explicit jumps, loop
   counters and call frames. Mutants affect instruction selection only. */
const char *const mode_name[MODES] = {
    "correct", "narrow-mul", "shift-32", "signed-lt", "dead-store", "early-exit"
};

typedef enum {
    IMM, MOV, PLUS, MINUS, TIMES, TIMES32, EOR, LEFT, LEFT32, RIGHT, BELOW,
    LESS, ANDI, READ, WRITE, JZ, JMP, DJNZ, INVOKE, RETURN
} Opcode;
typedef struct { Opcode op; Id dst, src; Word arg; } Inst;
typedef struct { unsigned n; Inst code[ROWS * 4]; } Code;
typedef struct { Id start, jump, copy; } Control;

static Id emit(Code *c, Opcode op, Id d, Id s, Word a)
{
    CHECK(c->n < ROWS * 4);
    c->code[c->n] = (Inst){op, d, s, a};
    return c->n++;
}

static void compile(Code *c, const Function *f, Mode mode)
{
    Control stack[ROWS], *top = stack;
    c->n = 0;
    for (Id i = 2; i < f->end; ++i) {
        Row r = f->rows[i];
        switch (r.op) {
        case CONST: emit(c, IMM, i, 0, r.imm); break;
        case XOR: case ADD: case SUB: case MUL: case ULT: case SHL: case SHR: {
            static const Opcode select[] = {
                [ADD] = PLUS, [SUB] = MINUS, [MUL] = TIMES, [XOR] = EOR,
                [ULT] = BELOW, [SHL] = LEFT, [SHR] = RIGHT
            };
            Opcode op = select[r.op];
            if (mode == NARROW_MUL && op == TIMES) op = TIMES32;
            if (mode == SHIFT_32 && op == LEFT) op = LEFT32;
            if (mode == SIGNED_LT && op == BELOW) op = LESS;
            emit(c, MOV, i, r.a, 0);
            emit(c, op, i, r.b, 0);
            break;
        }
        case MASK: emit(c, ANDI, i, r.a, r.imm); break;
        case LOAD: emit(c, READ, i, r.a, 0); break;
        case STORE: if (mode != DEAD_STORE) emit(c, WRITE, r.a, r.b, 0); break;
        case CALL:
            emit(c, MOV, i, r.a, 0);
            emit(c, INVOKE, i, r.b, r.imm);
            break;
        case IF:
            ++top;
            top->jump = emit(c, JZ, r.a, 0, 0);
            break;
        case ELSE:
            top->copy = emit(c, MOV, 0, 0, 0);
            c->code[top->jump].arg = c->n + 1;
            top->jump = emit(c, JMP, 0, 0, 0);
            break;
        case PHI:
            c->code[top->copy] = (Inst){MOV, i, r.a, 0};
            emit(c, MOV, i, r.b, 0);
            c->code[top->jump].arg = c->n;
            --top;
            break;
        case LOOP:
            if (mode == EARLY_EXIT && r.imm > 1) --r.imm;
            emit(c, MOV, i, r.a, 0);
            emit(c, IMM, i + REGISTERS, 0, r.imm);
            ++top;
            top->start = i;
            top->jump = c->n;
            break;
        case NEXT:
            emit(c, MOV, top->start, r.a, 0);
            emit(c, DJNZ, top->start + REGISTERS, 0, top->jump);
            emit(c, MOV, i, top->start, 0);
            --top;
            break;
        case RET: emit(c, RETURN, r.a, 0, 0); break;
        default: abort();
        }
    }
    CHECK(top == stack);
}

static Word run(const Code *program, unsigned fn, Word a, Word b, Word *mem)
{
    Word reg[2 * REGISTERS] = {a, b};
    const Code *c = program + fn;
    for (Id pc = 0; pc < c->n;) {
        Inst i = c->code[pc++];
        Word *d = reg + i.dst, s = reg[i.src];
        switch (i.op) {
        case IMM: *d = i.arg; break;
        case MOV: *d = s; break;
        case PLUS: *d += s; break;
        case MINUS: *d -= s; break;
        case TIMES: *d *= s; break;
        case TIMES32: *d = (uint32_t)(*d * s); break;
        case EOR: *d ^= s; break;
        case LEFT: *d <<= s & 63; break;
        case LEFT32: *d <<= s & 31; break;
        case RIGHT: *d >>= s & 63; break;
        case BELOW: *d = *d < s; break;
        case LESS: *d = (int64_t)*d < (int64_t)s; break;
        case ANDI: *d = s & i.arg; break;
        case READ: CHECK(s < WORDS); *d = mem[s]; break;
        case WRITE: CHECK(*d < WORDS); mem[*d] = s; break;
        case JZ: if (!*d) pc = i.arg; break;
        case JMP: pc = i.arg; break;
        case DJNZ: if (--*d) pc = i.arg; break;
        case INVOKE: *d = run(program, i.arg, *d, s, mem); break;
        case RETURN: return *d;
        }
    }
    abort();
}

Output execute(const Program *p, const Input *in, Mode mode)
{
    Code code[FUNCTIONS];
    for (unsigned i = 0; i < p->count; ++i) compile(&code[i], p->fn + i, mode);
    Output out;
    memcpy(out.mem, in->mem, sizeof out.mem);
    out.result = run(code, 0, in->a, in->b, out.mem);
    return out;
}
