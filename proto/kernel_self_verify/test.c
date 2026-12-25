#include "kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "failed at line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)
#define COUNT(a) (sizeof(a) / sizeof *(a))

/* Independent semantics. Replay on single Boolean values, not packed
 * formulas. A syntactic side condition must hold at every valuation, even
 * one where the hypothesis is false. */
static bool bit(unsigned mask, unsigned v) { return (mask >> v) & 1; }

static bool reference(const uint8_t *p, size_t n, unsigned a, unsigned j) {
    if (!p || a > 15 || j > 15) return false;
    for (unsigned v = 0; v < 4; v++) {
        bool s[STACK] = {false};
        unsigned h = 0;
        for (size_t i = 0; i < n; i++) {
            unsigned op = p[i], family = op >> 4;
            bool f = bit(op, v);
            if (op == HYP || op == TOP || op == DUP) {
                if (h == STACK || (op == DUP && !h)) return false;
                s[h] = op == TOP || (op == HYP ? bit(a, v) : s[h-1]);
                h++;
            } else if (op == DROP || family == 2 || family == 3) {
                if (!h) return false;
                if (op == DROP) h--;
                else if (family == 2) s[h-1] = !f || s[h-1];
                else {
                    if (s[h-1]) return false;
                    s[h-1] = f;
                }
            } else {
                if (h < 2) return false;
                bool x = s[h-2], y = s[h-1];
                if (op == SWAP) { s[h-2] = y; s[h-1] = x; continue; }
                h--;
                if (op == BOTH) s[h-1] = x && y;
                else if (op == EITHER) s[h-1] = x || y;
                else if (op == CONTRADICT) {
                    if (x == y) return false;
                    s[h-1] = false;
                } else if (family == 1) {
                    if (y != (!x || f)) return false;
                    s[h-1] = f;
                } else if (family == 4) {
                    if (x != (!f || !y)) return false;
                    s[h-1] = !f;
                } else if (family == 5) {
                    if (x != (!y || f)) return false;
                    s[h-1] = f;
                } else return false;
            }
        }
        if (h != 1 || s[0] != bit(j, v)) return false;
    }
    return true;
}

static bool entails(unsigned a, unsigned j) {
    if (a > 15 || j > 15) return false;
    for (unsigned v = 0; v < 4; v++) if (bit(a,v) && !bit(j,v)) return false;
    return true;
}

typedef struct { unsigned a, j; uint8_t proof[16]; size_t n; } Example;
#define PROOF(a,j,...) {a, j, {__VA_ARGS__}, sizeof (uint8_t[]){__VA_ARGS__}}
static const Example examples[] = {
    PROOF(P, P, HYP),
    PROOF(Q, Q, HYP, DUP, BOTH),
    PROOF(P, TRUE_SET, HYP, TOP, SWAP, DROP),
    PROOF(Q, TRUE_SET, HYP, TOP, EITHER),
    PROOF(P, 11, HYP, INTRO | Q),
    PROOF(0, P, HYP, TOP, CONTRADICT, ABSURD | P),
    PROOF(8, Q, HYP, TOP, MP | P, HYP, TOP, MP | 13, MP | Q),
    PROOF(1, 5, HYP, TOP, MP | 13, HYP, TOP, MP | 3, MT | P),
    PROOF(4, Q, HYP, TOP, MP | 14, HYP, TOP, MP | 5, DS | Q)
};

static void regression(void) {
    unsigned positive = 0;
    for (unsigned a = 0; a < 16; a++) {
        for (unsigned j = 0; j < 16; j++) {
            uint8_t p[] = {HYP, TOP, MP | j};
            bool ok = accepts(p, sizeof p, a, j);
            CHECK(ok == entails(a, j));
            CHECK(ok == reference(p, sizeof p, a, j));
            positive += ok;
        }
    }
    CHECK(positive == 81);
    for (size_t i = 0; i < COUNT(examples); i++) {
        const Example *e = &examples[i];
        CHECK(accepts(e->proof, e->n, e->a, e->j));
        CHECK(reference(e->proof, e->n, e->a, e->j));
    }
    uint8_t bad[] = {TOP, DUP, DUP, DUP, DROP, DROP, DROP};
    CHECK(!accepts(bad, sizeof bad, P, TRUE_SET));
    CHECK(!accepts(bad, 0, P, P));
    CHECK(!accepts(bad, 1, 16, TRUE_SET));
    CHECK(!accepts(bad, 1, P, 255));
    CHECK(!accepts(NULL, 1, P, P));
    static uint8_t long_proof[1000001];
    long_proof[0] = HYP;
    for (size_t i = 1; i < sizeof long_proof; i++) long_proof[i] = i % 2 ? DUP : DROP;
    CHECK(accepts(long_proof, sizeof long_proof, P, P));
    long_proof[sizeof long_proof - 1] = 0xff;
    CHECK(!accepts(long_proof, sizeof long_proof, P, P));
    printf("entailed_pairs=%u rule_examples=%zu\n", positive, COUNT(examples));
}

static uint32_t random_word(void) {
    static uint32_t x = 0x725fc3a1;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

static void fuzz(unsigned runs) {
    unsigned failures = 0, accepted = 0, invalid_goals = 0;
    for (unsigned t = 0; t < runs; t++) {
        const Example *e = &examples[random_word() % COUNT(examples)];
        uint8_t bytes[128];
        size_t n = e->n, i = random_word() % n;
        memcpy(bytes, e->proof, n);
        switch (random_word() % 6) {
        case 0: bytes[i] ^= 1u << (random_word() % 8); break;
        case 1: n = i; break;
        case 2: bytes[n++] = random_word(); break;
        case 3:
            n = random_word() % sizeof bytes;
            for (size_t k = 0; k < n; k++) bytes[k] = random_word();
            break;
        case 4:
            memmove(bytes + i + 1, bytes + i, n - i);
            bytes[i] = random_word();
            n++;
            break;
        case 5: bytes[i] = random_word() % 96; break;
        }
        if (n == e->n && !memcmp(bytes, e->proof, n)) bytes[i] ^= 1;
        CHECK(n != e->n || memcmp(bytes, e->proof, n));
        unsigned a = e->a, j = e->j;
        if (t % 2) {
            a = random_word() & 15;
            j = random_word() & 15;
        }
        invalid_goals += !entails(a, j);
        bool ok = accepts(bytes, n, a, j);
        bool expected = reference(bytes, n, a, j);
        /* A mutation may itself be another proof; check both the syntax
         * oracle and semantic consequence instead of counting it as bad. */
        if (ok != expected || (ok && !entails(a, j))) failures++;
        accepted += ok;
    }
    printf("fuzz_streams_tested=%u\nvalid_mutants=%u\nfuzz_failures=%u\n", runs, accepted, failures);
    printf("unentailed_fuzz_goals=%u\n", invalid_goals);
    CHECK(!failures && invalid_goals && accepted);
}

int main(void) {
    regression();
    fuzz(100000);
    return 0;
}
