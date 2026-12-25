#include "kernel.h"

typedef struct {
    unsigned height;
    uint8_t atom[STACK];
} State;

/* The induction checker instruments this sole stack access, before any
 * pointer arithmetic. It enumerates the actual transition function below. */
static uint8_t *cell(State *s, unsigned i) {
#ifdef WATCH_SLOT
    WATCH_SLOT(i);
#endif
    return s->atom + i;
}

static bool push(State *s, uint8_t x) {
    if (s->height == STACK) return false;
    *cell(s, s->height) = x;
    s->height++;
    return true;
}

/* Erase popped slots to keep the finite state representation canonical. */
static bool pop(State *s, uint8_t *x) {
    if (s->height == 0) return false;
    s->height--;
    uint8_t *p = cell(s, s->height);
    *x = *p;
    *p = 0;
    return true;
}

static uint8_t negate(uint8_t a) {
    return TRUE_SET ^ a;
}

static uint8_t implies(uint8_t a, uint8_t b) {
    return negate(a) | b;
}

/* Rejected transitions halt immediately, even if they popped an operand.
 * No transition calls another or scans the input. */
static bool step(State *s, uint8_t axioms, uint8_t op) {
    uint8_t a, b;
    switch (op) {
    case HYP:
        return push(s, axioms);
    case TOP:
        return push(s, TRUE_SET);
    case DUP:
        if (!pop(s, &a)) return false;
        return push(s, a) && push(s, a);
    case DROP:
        return pop(s, &a);
    case SWAP:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        return push(s, b) && push(s, a);
    case BOTH:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        return push(s, a & b);
    case EITHER:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        return push(s, a | b);
    case CONTRADICT:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        if (a != negate(b)) return false;
        return push(s, FALSE_SET);
    }
    uint8_t f = op & TRUE_SET;
    switch (op & 0xf0) {
    case MP:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        if (b != implies(a, f)) return false;
        return push(s, f);
    case INTRO:
        if (!pop(s, &a)) return false;
        return push(s, implies(f, a));
    case ABSURD:
        if (!pop(s, &a) || a != FALSE_SET) return false;
        return push(s, f);
    case MT:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        if (a != implies(f, negate(b))) return false;
        return push(s, negate(f));
    case DS:
        if (!pop(s, &b) || !pop(s, &a)) return false;
        if (a != (negate(b) | f)) return false;
        return push(s, f);
    default:
        return false;
    }
}

static bool finish(State *s, uint8_t judgment) {
    uint8_t last;
    return pop(s, &last) && !s->height && last == judgment;
}

/* Instantiate the same dataflow over native words here and over symbolic
 * ripple-borrow bits in the induction proof. n is immutable, r is fuel. */
#define CURSOR(sub, n, r, one, index, next) do { \
    (index) = sub(POS, n, r); \
    (next) = sub(DEC, r, one); \
} while (0)

#ifndef INDUCTION
#define WORD_SUB(id, a, b) ((a) - (b))

bool accepts(const uint8_t *input, size_t n, uint8_t axioms, uint8_t judgment) {
    if (!input || axioms > TRUE_SET || judgment > TRUE_SET) return false;
    State s = {0};
    size_t remaining = n;
    while (remaining != 0) {
        size_t i, next;
        CURSOR(WORD_SUB, n, remaining, 1, i, next);
        if (!step(&s, axioms, input[i])) return false;
        remaining = next;
    }
    return finish(&s, judgment);
}
#endif
