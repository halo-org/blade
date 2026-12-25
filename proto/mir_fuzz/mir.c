#include "mir.h"

#include <inttypes.h>
#include <string.h>

static bool produces(Op op)
{
    return op != IF && op != ELSE && op != STORE && op != RET;
}

/* The top scope is copied at each split. The then scope is saved separately
   until the merge, so an else instruction cannot read a then-local value. */
typedef struct {
    bool live[REGISTERS], then[REGISTERS];
    Op kind;
    Word multiplier;
} Scope;

static bool check_fn(const Program *p, unsigned fn, Word work[FUNCTIONS])
{
    const Function *f = p->fn + fn;
    if (f->end < 3 || f->end > REGISTERS || f->rows[f->end - 1].op != RET) return false;
    Scope stack[ROWS + 1];
    unsigned depth = 0;
    stack[0] = (Scope){ .live = {true, true}, .multiplier = 1 };
    for (Id i = 2; i < f->end; ++i) {
        Row r = f->rows[i];
        Scope *s = stack + depth;
        if ((unsigned)r.op >= OPS || r.a >= i || r.b >= i) return false;
        if (r.op == PHI) {
            if (!depth || s->kind != ELSE || !s->then[r.a] || !s->live[r.b]) return false;
        } else {
            if (arity(r.op) >= 1 && !s->live[r.a]) return false;
            if (arity(r.op) == 2 && !s->live[r.b]) return false;
        }
        /* Sum both branch arms and multiply by enclosing trip counts.
           Calls strictly increase the function number, so this terminates
           and the callee upper bound is already available. */
        Word cost = 1;
        if (r.op == CALL) {
            if (r.imm <= fn || r.imm >= p->count) return false;
            cost += work[r.imm];
        }
        work[fn] += cost * s->multiplier;
        if (work[fn] > MAX_WORK) return false;
        switch (r.op) {
        case LOOP: case IF:
            if (r.op == LOOP && (!r.imm || r.imm > MAX_TRIPS)) return false;
            stack[++depth] = *s;
            stack[depth].kind = r.op;
            if (r.op == LOOP) stack[depth].multiplier *= r.imm;
            break;
        case ELSE:
            if (!depth || s->kind != IF) return false;
            memcpy(s->then, s->live, sizeof s->then);
            memcpy(s->live, stack[depth - 1].live, sizeof s->live);
            s->kind = ELSE;
            break;
        case NEXT:
            if (!depth || s->kind != LOOP) return false;
            --depth;
            break;
        case PHI: --depth; break;
        case LOAD: case STORE:
            if (r.a < 2 || f->rows[r.a].op != MASK || f->rows[r.a].imm >= WORDS) return false;
            break;
        case RET: if (depth || i + 1 != f->end) return false; break;
        default: break;
        }
        if (produces(r.op)) stack[depth].live[i] = true;
    }
    return true;
}

bool valid(const Program *p)
{
    if (!p->count || p->count > FUNCTIONS) return false;
    Word work[FUNCTIONS] = {0};
    for (unsigned n = p->count; n; --n)
        if (!check_fn(p, n - 1, work)) return false;
    return true;
}

unsigned size(const Program *p)
{
    unsigned n = 0;
    for (unsigned i = 0; i < p->count; ++i) n += p->fn[i].end - 2;
    return n;
}

/* Find the next sibling boundary of a validated IF/ELSE/LOOP. */
Id boundary(const Function *f, Id start)
{
    unsigned nested = 0;
    for (Id i = start + 1; i < f->end; ++i) {
        Op op = f->rows[i].op;
        if (op == IF || op == LOOP) ++nested;
        else if (op == PHI || op == NEXT) {
            if (!nested) return i;
            --nested;
        } else if (op == ELSE && !nested) return i;
    }
    abort();
}

void dump(const Program *p, const Input *in)
{
    static const char *const names[OPS] = {
        "const", "add", "sub", "mul", "xor", "shl", "shr", "ult", "mask", "load",
        "store", "call", "if", "else", "phi", "loop", "next", "ret"
    };
    printf("args 0x%" PRIx64 " 0x%" PRIx64 "\nmem", in->a, in->b);
    for (unsigned i = 0; i < WORDS; ++i) printf(" 0x%" PRIx64, in->mem[i]);
    putchar('\n');
    for (unsigned j = 0; j < p->count; ++j) {
        const Function *f = p->fn + j;
        printf("fn %u(%%0, %%1)\n", j);
        for (Id i = 2; i < f->end; ++i) {
            Row r = f->rows[i];
            printf("  %%%u: %s", i, names[r.op]);
            if (arity(r.op)) printf(" %%%u", r.a);
            if (arity(r.op) == 2) printf(" %%%u", r.b);
            if (r.op == CALL || r.op == CONST || r.op == MASK || r.op == LOOP)
                printf(" 0x%" PRIx64, r.imm);
            putchar('\n');
        }
    }
}
