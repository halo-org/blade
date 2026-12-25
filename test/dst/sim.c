#include "dst.h"

#include <string.h>

/* SplitMix64. Resolve every environmental choice before running the first
   actor; deleting a turn cannot change the inputs of any surviving turn. */
static uint64_t next(uint64_t *state)
{
    uint64_t x = (*state += UINT64_C(0x9e3779b97f4a7c15));
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

void generate(enum Workload w, uint64_t seed, Schedule *s)
{
    static const unsigned actors[] = {
        WRITER, WRITER, WRITER, WRITER, WRITER, REBOOT, REBOOT,
        SYNC_A, SYNC_A, SYNC_A, SYNC_B, SYNC_B, SYNC_B, SYNC_C, SYNC_C, SYNC_C
    };
    s->count = STEPS;
    for (unsigned i = 0; i < STEPS; ++i) {
        uint64_t x = next(&seed);
        s->steps[i] = (Choice){
            w == WAL ? actors[x & 15] : x % MODULES, 1 + ((x >> 4) & 3),
            ((x >> 6 & 7) == 0 ? IO_ERROR : 0) | ((x >> 9 & 7) == 0 ? DROP : 0) |
            ((x >> 12 & 7) == 0 ? OOM : 0), x >> 32
        };
    }
}

enum Finding run(enum Workload w, bool inject, const Schedule *s, Trace *t)
{
    t->count = 0;
    if ((w != WAL && w != CACHE) || s->count > STEPS) return INVALID;
    for (unsigned i = 0; i < s->count; ++i) {
        Choice c = s->steps[i];
        if (c.actor >= (w == WAL ? REBOOT + 1 : MODULES) || !c.ticks || c.ticks > 4 ||
            (c.faults & ~(IO_ERROR | DROP | OOM))) return INVALID;
    }
    return w == WAL ? wal(inject, s, t) : cache(inject, s, t);
}

bool discover(enum Workload w, uint64_t limit, uint64_t *seed, Schedule *s)
{
    Trace t;
    for (*seed = 0; *seed < limit; ++*seed) {
        generate(w, *seed, s);
        enum Finding f = run(w, true, s, &t);
        if (f == LOST_PREFIX || f == STALE_PROOF) {
            s->count = t.count;
            return true;
        }
    }
    return false;
}

static Schedule cut(const Schedule *s, unsigned i, unsigned n)
{
    Schedule t = *s;
    t.count -= n;
    memmove(t.steps + i, t.steps + i + n, (t.count - i) * sizeof(Choice));
    return t;
}

static bool accept(enum Workload w, enum Finding f, Schedule *s, const Schedule *candidate)
{
    Trace t;
    if (run(w, true, candidate, &t) != f || run(w, false, candidate, &t) != HOLDS)
        return false;
    *s = *candidate;
    return true;
}

void shrink(enum Workload w, Schedule *s)
{
    Trace t;
    enum Finding f = run(w, true, s, &t);
    if (f == HOLDS || f == INVALID) return;
    bool changed;
    do {
        changed = false;
        for (unsigned n = s->count; n; n /= 2) {
            for (unsigned i = 0; i + n <= s->count;) {
                Schedule candidate = cut(s, i, n);
                if (accept(w, f, s, &candidate)) changed = true;
                else ++i;
            }
        }
        for (unsigned i = 0; i < s->count; ++i) {
            for (unsigned bit = IO_ERROR; bit <= OOM; bit <<= 1) {
                if (!(s->steps[i].faults & bit)) continue;
                Schedule candidate = *s;
                candidate.steps[i].faults &= ~bit;
                changed |= accept(w, f, s, &candidate);
            }
            if (s->steps[i].ticks > 1) {
                Schedule candidate = *s;
                --candidate.steps[i].ticks;
                changed |= accept(w, f, s, &candidate);
            }
            if (s->steps[i].value) {
                Schedule candidate = *s;
                candidate.steps[i].value = 0;
                changed |= accept(w, f, s, &candidate);
            }
        }
    } while (changed);
}

bool minimal(enum Workload w, const Schedule *s)
{
    Trace t;
    enum Finding f = run(w, true, s, &t);
    if (f == HOLDS || f == INVALID || run(w, false, s, &t) != HOLDS) return false;
    for (unsigned i = 0; i < s->count; ++i) {
        Schedule smaller = cut(s, i, 1);
        if (run(w, true, &smaller, &t) == f) return false;
    }
    return true;
}
