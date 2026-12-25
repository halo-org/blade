/* Finite induction certificate for the actual step(), finish() and CURSOR.
 * No bound on proof length or search for short counterexamples. The trusted
 * bridge is the C fold in accepts(): a valid n-byte object, blank stack,
 * r=n, no step at r=0, reject on failure, otherwise recur on next fuel.
 * This is a proof of that machine, not of C compilation or the host ABI. */
#include "kernel.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static void reject(const char *obligation) {
    fprintf(stderr, "unproved: %s\n", obligation);
    exit(1);
}

static unsigned touches, slots;
static void observe(unsigned slot) {
    if (slot >= STACK) reject("stack access");
    slots |= 1u << slot;
    touches++;
}
#define INDUCTION
#define WATCH_SLOT(i) observe(i)
#include "kernel.c"

_Static_assert(STACK == 3 && TRUE_SET == 15 && CHAR_BIT == 8, "proof domains");
_Static_assert(sizeof(size_t) == 8, "64-bit cursor model");

/* Prove the finite sequents inside the kernel. For A subset J, A -> J
 * is TOP, so HYP; TOP; MP J is a proof. Independently check the sequent
 * valuation by valuation too: a buggy MP cannot certify itself. */
static bool proved[16][16];
static unsigned lemmas;
static void prove(unsigned a, unsigned j, const char *name) {
    if (a > TRUE_SET || j > TRUE_SET) reject("formula domain");
    if (proved[a][j]) return;
    for (unsigned v = 0; v < 4; v++) {
        if ((a >> v & 1) && !(j >> v & 1)) reject(name);
    }
    proved[a][j] = true;
    lemmas++;
}

/* Defer native replay until all structural obligations pass, so even a
 * broken cursor cannot cause an unsafe read in the proof harness. */
static void replay_lemmas(void) {
    for (unsigned a = 0; a < 16; a++) {
        for (unsigned j = 0; j < 16; j++) {
            if (!proved[a][j]) continue;
            uint8_t proof[] = {HYP, TOP, MP | j};
            if (!accepts(proof, sizeof proof, a, j)) reject("kernel replay");
        }
    }
}

/* All and only canonical states: active nibbles followed by zeroes. */
static bool shape(const State *s) {
    if (s->height > STACK) return false;
    for (unsigned i = 0; i < STACK; i++) {
        if (s->atom[i] > TRUE_SET || (i >= s->height && s->atom[i])) return false;
    }
    return true;
}

/* Holds(s) is the set of valuations making every live stack entry true.
 * Prefix invariant: shape(s) AND A subset Holds(s). */
static unsigned holds(const State *s) {
    unsigned mask = TRUE_SET;
    for (unsigned i = 0; i < s->height; i++) mask &= s->atom[i];
    return mask;
}

static void stack_induction(void) {
    State empty = {0};
    if (!shape(&empty)) reject("base shape");
    prove(TRUE_SET, holds(&empty), "base truth");
    unsigned states = 0, transitions = 0, exits = 0;
    for (unsigned h = 0; h <= STACK; h++) {
        for (unsigned code = 0; code < (1u << (4*h)); code++) {
            State s = {.height=h};
            for (unsigned k = 0; k < h; k++) s.atom[k] = code >> (4*k) & 15;
            if (!shape(&s)) reject("enumeration");
            states++;
            unsigned invariant = holds(&s);
            for (unsigned j = 0; j <= TRUE_SET; j++) {
                State final = s;
                touches = slots = 0;
                bool ok = finish(&final, j);
                if (touches > 1) reject("exit cost");
                prove(slots, (1u << STACK) - 1, "exit memory");
                /* Stronger than needed: Holds(s) subset J independently of A. */
                if (ok) prove(invariant, j, "accepted judgment");
                exits++;
            }
            for (unsigned a = 0; a <= TRUE_SET; a++) {
                for (unsigned op = 0; op <= UINT8_MAX; op++) {
                    State t = s;
                    touches = slots = 0;
                    bool ok = step(&t, a, op);
                    transitions++;
                    /* Access monitoring covers rejecting transitions too. */
                    if (touches > 4) reject("step cost");
                    prove(slots, (1u << STACK) - 1, "step memory");
                    if (!ok) continue;
                    if (!shape(&t)) reject("shape preservation");
                    /* For every valuation: A(v) and Holds(s,v) imply
                     * Holds(t,v). This includes unreachable states. */
                    prove(a & invariant, holds(&t), "rule soundness");
                }
            }
        }
    }
    printf("canonical_states=%u step_cases=%u finish_cases=%u\n",
           states, transitions, exits);
}

/* Inductive bit transducer for *all* n,r, not a sample of word lengths.
 * A flag is the final borrow of its subtraction on the low prefix so far,
 * hence unsigned less-than there. NZ accumulates nonzero bits of r.
 * POS = n-r, DEC = r-1. The other borrows compare those results. */
enum { POS, DEC, INDEX_LT_N, NEXT_LT_R, N_LT_NEXT, NZ, FLAGS };
#define BIT(i) (1u << (i))

static unsigned subtract_bit(unsigned id, int x, int y, unsigned in, unsigned *out) {
    int borrow = (in & BIT(id)) != 0;
    int d = x - y - borrow;
    if (d < 0) *out |= BIT(id);
    return d < 0 ? d + 2 : d;
}

static unsigned advance(unsigned flags, unsigned n, unsigned r, unsigned one) {
    unsigned out = (r || (flags & BIT(NZ))) ? BIT(NZ) : 0;
    unsigned i, next;
#define SUB_BIT(id,x,y) subtract_bit(id, x, y, flags, &out)
    CURSOR(SUB_BIT, n, r, one, i, next);
    SUB_BIT(INDEX_LT_N, i, n);
    SUB_BIT(NEXT_LT_R, next, r);
    SUB_BIT(N_LT_NEXT, n, next);
#undef SUB_BIT
    return out;
}

/* After k bits, reachable is exactly the projection of all k-bit n,r
 * prefixes onto the six flags: start empty, then extend by all four pairs.
 * Equal flag vectors have identical continuations. Final guard is r<=n
 * and r!=0. The two conclusions give i<n and 0<=next<r<=n. */
static void cursor_induction(void) {
    bool reachable[BIT(FLAGS)] = {true};
    unsigned width = CHAR_BIT * sizeof(size_t);
    for (unsigned k = 0; k < width; k++) {
        bool after[BIT(FLAGS)] = {false};
        for (unsigned s = 0; s < BIT(FLAGS); s++) {
            if (!reachable[s]) continue;
            unsigned guard = 0, safe = 0, decreases = 0;
            for (unsigned pair = 0; pair < 4; pair++) {
                unsigned t = advance(s, pair & 1, pair >> 1, k == 0);
                after[t] = true;
                if ((t & BIT(NZ)) && !(t & BIT(POS))) guard |= BIT(pair);
                if (t & BIT(INDEX_LT_N)) safe |= BIT(pair);
                if (!(t & (BIT(DEC) | BIT(N_LT_NEXT))) && (t & BIT(NEXT_LT_R)))
                    decreases |= BIT(pair);
            }
            prove(guard, safe, "input access");
            prove(guard, decreases, "strict fuel decrease");
        }
        for (unsigned s = 0; s < BIT(FLAGS); s++) reachable[s] = after[s];
    }
    printf("cursor_word_bits=%u\n", width);
}

int main(void) {
    cursor_induction();
    stack_induction();
    replay_lemmas();
    printf("kernel_checked_sequents=%u\n", lemmas);
    puts("proved: stack/input bounds, strict fuel decrease, judgment soundness");
    puts("invariants_machine_checked=3");
    return 0;
}
