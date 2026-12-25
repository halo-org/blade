#include "sim.h"
#include <string.h>

/* SplitMix64. Generate all inputs before running any actor: deleting a step
   never changes the random choices made by later steps. */
static uint64_t next(uint64_t *state) {
    uint64_t x = (*state += UINT64_C(0x9e3779b97f4a7c15));
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

void generate(uint64_t seed, Schedule *s) {
    s->count = STEPS;
    for (unsigned i = 0; i < s->count; i++) {
        uint64_t x = next(&seed);
        unsigned pick = x & 15;
        s->steps[i] = (Choice){
            .actor = pick < 7 ? WRITER : pick < 14 ? FLUSHER : REBOOT,
            .ticks = 1 + ((x >> 4) & 3),
            .faults = ((x >> 6 & 7) == 0 ? IO_ERROR : 0) |
                      ((x >> 9 & 7) == 0 ? DROP : 0) |
                      ((x >> 12 & 7) == 0 ? OOM : 0),
            .value = x >> 32
        };
    }
}

bool discover(Property property, void *context, uint64_t limit,
              uint64_t *seed, Schedule *witness) {
    for (*seed = 0; *seed < limit; ++*seed) {
        generate(*seed, witness);
        if (property(witness, context)) return true;
    }
    return false;
}

static bool accept(Property property, void *context, unsigned finding,
                   Schedule *s, const Schedule *candidate) {
    if (property(candidate, context) != finding) return false;
    *s = *candidate;
    return true;
}

void shrink(Property property, void *context, Schedule *s) {
    unsigned finding = property(s, context);
    if (!finding) return;
    bool changed;
    do {
        changed = false;
        for (unsigned n = s->count; n; n /= 2) {
            for (unsigned i = 0; i + n <= s->count;) {
                Schedule t = *s;
                t.count -= n;
                memmove(&t.steps[i], &t.steps[i + n], (t.count - i) * sizeof(Choice));
                if (accept(property, context, finding, s, &t)) changed = true;
                else i++;
            }
        }
        for (unsigned i = 0; i < s->count; i++) {
            for (unsigned bit = IO_ERROR; bit <= OOM; bit <<= 1) {
                if (!(s->steps[i].faults & bit)) continue;
                Schedule t = *s;
                t.steps[i].faults &= ~bit;
                changed |= accept(property, context, finding, s, &t);
            }
            if (s->steps[i].ticks > 1) {
                Schedule t = *s;
                --t.steps[i].ticks;
                changed |= accept(property, context, finding, s, &t);
            }
            if (s->steps[i].value) {
                Schedule t = *s;
                t.steps[i].value = 0;
                changed |= accept(property, context, finding, s, &t);
            }
        }
    } while (changed);
}
