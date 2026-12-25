#include "mir.h"

/* Each case is keyed directly by its seed, independent of the campaign. */
static Word draw(Word *s)
{
    *s ^= *s >> 12;
    *s ^= *s << 25;
    *s ^= *s >> 27;
    return *s * UINT64_C(2685821657736338717);
}

static Word value(Word *s)
{
    static const Word edge[] = {
        0, 1, 2, UINT64_MAX, INT64_MAX, (Word)INT64_MAX + 1,
        31, 32, 63, 64, 65, 127, UINT32_MAX, (Word)UINT32_MAX + 1
    };
    Word k = draw(s);
    return k & 1 ? draw(s) : edge[(k >> 1) % (sizeof edge / sizeof *edge)];
}

static Id emit(Function *f, Op op, Id a, Id b, Word imm)
{
    CHECK(f->end < REGISTERS);
    f->rows[f->end] = (Row){op, a, b, imm};
    return f->end++;
}

/* Thread a live value through each region. %0, %1 and a local literal
   dominate every instruction; no random operand can name a sibling arm. */
static Id chain(Word *s, Function *f, Id v)
{
    unsigned n = 1 + draw(s) % 4;
    while (n--) {
        Op op = ADD + draw(s) % (ULT - ADD + 1);
        Id rhs = draw(s) % 3;
        v = draw(s) % 3 ? emit(f, op, v, rhs, 0) : emit(f, op, rhs, v, 0);
    }
    return v;
}

static Id diamond(Word *s, Function *f, Id v)
{
    Id cond = emit(f, ULT, v, draw(s) % 3, 0);
    emit(f, IF, cond, 0, 0);
    Id left = chain(s, f, v);
    emit(f, ELSE, 0, 0, 0);
    Id right = chain(s, f, v);
    return emit(f, PHI, left, right, 0);
}

static Id loop(Word *s, Function *f, Id v)
{
    Id arg = emit(f, LOOP, v, 0, 1 + draw(s) % MAX_TRIPS);
    Id body = draw(s) % 3 ? chain(s, f, arg) : diamond(s, f, arg);
    body = emit(f, ADD, body, arg, 0);
    return emit(f, NEXT, body, 0, 0);
}

static Id array(Word *s, Function *f, Id v)
{
    Id index = emit(f, MASK, v, 0, draw(s) % WORDS);
    Id old = emit(f, LOAD, index, 0, 0);
    Id changed = emit(f, XOR, old, v, 0);
    emit(f, STORE, index, changed, 0);
    return draw(s) % 2 ? emit(f, LOAD, index, 0, 0) : changed;
}

static Id arithmetic(Word *s, Function *f, Id v)
{
    Op ops[] = {ADD, SUB, MUL, SHL, SHR};
    for (unsigned left = 5; left; --left) {
        unsigned k = draw(s) % left;
        v = emit(f, ops[k], v, draw(s) % 3, 0);
        ops[k] = ops[left - 1];
    }
    return v;
}

void generate(uint64_t seed, Program *p, Input *in)
{
    Word state = seed + UINT64_C(0x9e3779b97f4a7c15);
    if (!state) state = 1;
    in->a = value(&state);
    in->b = value(&state);
    for (unsigned i = 0; i < WORDS; ++i) in->mem[i] = value(&state);
    p->count = 2 + draw(&state) % (FUNCTIONS - 1);
    for (unsigned n = 0; n < p->count; ++n) {
        Function *f = p->fn + n;
        f->end = 2;
        emit(f, CONST, 0, 0, value(&state));
        Id v = draw(&state) % 3;
        enum Region { ARITH, DIAMOND, LOOPED, MEMORY, SIMPLE, INVOKE };
        enum Region regions[] = {ARITH, DIAMOND, LOOPED, MEMORY, SIMPLE, INVOKE};
        unsigned left = n + 1 < p->count ? 6 : 5;
        while (left) {
            unsigned slot = draw(&state) % left;
            switch (regions[slot]) {
            case ARITH: v = arithmetic(&state, f, v); break;
            case DIAMOND: v = diamond(&state, f, v); break;
            case LOOPED: v = loop(&state, f, v); break;
            case MEMORY: v = array(&state, f, v); break;
            case SIMPLE: v = chain(&state, f, v); break;
            case INVOKE: v = emit(f, CALL, v, draw(&state) % 3, n + 1); break;
            }
            regions[slot] = regions[--left];
        }
        emit(f, RET, v, 0, 0);
    }
}
