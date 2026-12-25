#include "mir.h"

#include <string.h>

typedef struct {
    const Program *p;
    Trace visit;
    void *ctx;
} Eval;

static Word call(const Eval *e, unsigned fn, Word a, Word b, Word *mem);

/* Lexical evaluation of structured SSA, including exactly one predecessor
   for each phi. Word arithmetic wraps and shifts are modulo word width. */
static void block(const Eval *e, const Function *f, Word *v, Word *mem, Id lo, Id hi)
{
    for (Id i = lo; i < hi; ++i) {
        Row r = f->rows[i];
        Word a = v[r.a], b = v[r.b];
        if (e->visit && r.op >= ADD && r.op <= ULT) e->visit(e->ctx, r, a, b);
        switch (r.op) {
        case CONST: v[i] = r.imm; break;
        case ADD: v[i] = a + b; break;
        case SUB: v[i] = a - b; break;
        case MUL: v[i] = a * b; break;
        case SHL: v[i] = a << (b % 64); break;
        case SHR: v[i] = a >> (b % 64); break;
        case XOR: v[i] = a ^ b; break;
        case ULT: v[i] = a < b; break;
        case MASK: v[i] = a & r.imm; break;
        case LOAD: CHECK(a < WORDS); v[i] = mem[a]; break;
        case STORE: CHECK(a < WORDS); mem[a] = b; break;
        case CALL: v[i] = call(e, r.imm, a, b, mem); break;
        case IF: {
            Id alt = boundary(f, i), phi = boundary(f, alt);
            if (a) block(e, f, v, mem, i + 1, alt);
            else block(e, f, v, mem, alt + 1, phi);
            v[phi] = v[a ? f->rows[phi].a : f->rows[phi].b];
            i = phi;
            break;
        }
        case LOOP: {
            Id next = boundary(f, i);
            for (Word remaining = r.imm; remaining; --remaining) {
                v[i] = a;
                block(e, f, v, mem, i + 1, next);
                a = v[f->rows[next].a];
            }
            v[next] = a;
            i = next;
            break;
        }
        default: abort();
        }
    }
}

static Word call(const Eval *e, unsigned fn, Word a, Word b, Word *mem)
{
    const Function *f = e->p->fn + fn;
    Word v[REGISTERS] = {a, b};
    block(e, f, v, mem, 2, f->end - 1);
    return v[f->rows[f->end - 1].a];
}

Output interpret(const Program *p, const Input *in)
{
    return trace(p, in, NULL, NULL);
}

Output trace(const Program *p, const Input *in, Trace visit, void *ctx)
{
    Eval e = {p, visit, ctx};
    Output out;
    memcpy(out.mem, in->mem, sizeof out.mem);
    out.result = call(&e, 0, in->a, in->b, out.mem);
    return out;
}

bool differs(const Output *a, const Output *b)
{
    return a->result != b->result || memcmp(a->mem, b->mem, sizeof a->mem);
}
