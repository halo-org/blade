#include "elab.h"
#include <ctype.h>
#include <string.h>

/* A tactic consumes exactly one subgoal. Only successful primitive rules
   are serialized. The standalone checker does not link this file. */
static const char *cursor;
static unsigned tokens;
static Proof *out;

static int eat(const char *word) {
    while (isspace((unsigned char)*cursor)) ++cursor;
    size_t n = strlen(word);
    if (strncmp(cursor,word,n)) return 0;
    if (isalpha((unsigned char)*word) && cursor[n] &&
        !isspace((unsigned char)cursor[n]) && !strchr("{}",cursor[n])) return 0;
    cursor += n;
    ++tokens;
    return 1;
}

static int emit(unsigned opcode) {
    if (opcode > UINT8_MAX || out->n == MAX_PROOF || !step((uint8_t)opcode)) return 0;
    out->data[out->n++] = (uint8_t)opcode;
    return 1;
}

static int redex(Id i, int *position) {
    if (!i) return -1;
    int n = (*position)++;
    if (reduct(i)) return n;
    int l = redex(terms[i].a,position);
    return l >= 0 ? l : redex(terms[i].b,position);
}

static int normalize(void) {
    for (;;) {
        int position = 0;
        int n = redex(target(),&position);
        if (n < 0) return 1;
        if (!emit(REDUCE + n)) return 0;
    }
}

/* Search short nonnegative combinations, allowing repeated premises.
   The kernel repeats the arithmetic from scratch, never trusting search. */
static int search(const System *sys, Poly *sum, unsigned *ids, unsigned n,
                  unsigned left, unsigned first) {
    if (!left) {
        for (int k = 1; k <= 2; ++k) {
            if (!sufficient(&sys->goal,sum,k)) continue;
            for (unsigned j = 0; j < n; ++j) if (!emit(USE + ids[j])) return 0;
            return emit(k == 1 ? CLOSE : CLOSE_DOUBLE);
        }
        return 0;
    }
    for (unsigned i = first; i < sys->n; ++i) {
        ids[n] = i;
        for (unsigned j = 0; j < TERMS; ++j) sum->c[j] += sys->fact[i].c[j];
        if (search(sys,sum,ids,n+1,left-1,i)) return 1;
        for (unsigned j = 0; j < TERMS; ++j) sum->c[j] -= sys->fact[i].c[j];
    }
    return 0;
}

static int linear(void) {
    System sys;
    Poly sum = {0};
    unsigned ids[4];
    if (!constraints(&sys)) return 0;
    for (unsigned size = 0; size <= 4; ++size)
        if (search(&sys,&sum,ids,0,size,0)) return 1;
    return 0;
}

static int automatic(void) {
    enum Kind kind = terms[target()].kind;
    if (kind == IMP) return emit(INTRO) && automatic();
    if (kind == BOTH) return emit(SPLIT) && automatic() && automatic();
    if (!normalize()) return 0;
    Term t = terms[target()];
    switch (t.kind) {
    case EQ64: return emit(BIT_CASES);
    case EQ:
        if (t.a == t.b) return emit(REFL);
        return emit(ANTISYM) && linear() && linear();
    case LE: return linear();
    default: return 0;
    }
}

static int tactic(void) {
    for (;;) {
        if (eat("intro")) {
            if (!emit(INTRO)) return 0;
        } else if (eat("rewrite")) {
            Id old = target();
            if (!normalize() || target() == old) return 0;
        } else break;
    }
    if (eat("refl")) return emit(REFL);
    if (eat("auto")) return automatic();
    if (eat("induction")) {
        if (!eat("x") || !emit(INDUCT_X)) return 0;
    } else if (!eat("split") || !emit(SPLIT)) return 0;
    if (eat("auto")) return automatic() && automatic();
    return eat("{") && tactic() && eat("}") && eat("{") && tactic() && eat("}");
}

int elaborate(const char *script, Proof *proof, Stats *stats) {
    cursor = script;
    out = proof;
    out->n = tokens = 0;
    for (size_t i = 0; i < theorem_count; ++i) {
        if (!eat(names[i]) || !start(i)) return 0;
        unsigned before = tokens;
        size_t offset = out->n;
        if (!tactic() || target()) return 0;
        if (stats) stats[i] = (Stats){tokens-before,(unsigned)(out->n-offset)};
    }
    while (isspace((unsigned char)*cursor)) ++cursor;
    return !*cursor;
}
