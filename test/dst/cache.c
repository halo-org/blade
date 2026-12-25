#include "dst.h"

/* Four source units, three intermediate proofs and one linking obligation.
   Each edge carries its own linear copy of the prerequisite certificate. */
static const uint32_t deps[MODULES] = {0, 0, 0, 0, 3, 6, 12, 112};

bool check_dag(void)
{
    Protocol p = {.actors = MODULES};
    for (unsigned n = 0; n < MODULES; ++n) {
        if (deps[n] >> n) return false; /* topological numbering */
        unsigned inputs = 0;
        for (unsigned k = 0; k < n; ++k) {
            if (!(deps[n] & (1u << k))) continue;
            if (++inputs > 3 || p.channels == CHANNELS) return false;
            unsigned edge = p.channels++;
            p.links[edge] = (Channel){k, n};
            p.owns[k] |= 1u << edge;
            p.code[p.count++] = (Action){SEND, k, edge, edge};
            p.code[p.count++] = (Action){RECEIVE, n, edge, edge};
            p.code[p.count++] = (Action){USE, n, edge, edge};
        }
    }
    return linear(&p);
}

typedef struct {
    uint32_t key, certificate, pending, retry_at;
    enum { LOOKUP, BUILD, WRITE_BACK } phase;
} Slot;

/* Prove exact work for an acyclic call graph: local instructions plus one
   call to each dependency. Each module has at most three callees. A cache
   key packs all premise costs, one byte each, in canonical source order. */
static const uint32_t local[MODULES] = {3, 7, 11, 13, 5, 6, 4, 9};
static uint32_t key(unsigned n, const uint32_t *cert)
{
    uint32_t v = local[n];
    for (unsigned k = 0; k < n; ++k)
        if (deps[n] & (1u << k)) v = (v << 8) | cert[k];
    return v;
}

static uint32_t verify(uint32_t id)
{
    uint32_t work = 0;
    while (id) {
        work += id & 255;
        id >>= 8;
    }
    return work;
}

static enum Outcome turn(Slot *d, unsigned now, uint32_t wanted, unsigned faults,
                         bool inject)
{
    if (now < d->retry_at) return BACKOFF;
    if (d->phase == BUILD) {
        if (faults & OOM) return NO_MEMORY;
        d->pending = verify(wanted);
        d->phase = WRITE_BACK;
        return VERIFY;
    }
    if (faults & IO_ERROR) {
        d->retry_at = now + 2;
        return IO_FAILED;
    }
    if (faults & DROP) return DROPPED;
    if (d->phase == LOOKUP) {
        /* Mutant: retried reads skip validating the cached dependency key. */
        if (d->key == wanted || (inject && d->retry_at)) return CACHE_HIT;
        d->phase = BUILD;
        d->retry_at = 0;
        return CACHE_MISS;
    }
    d->key = wanted;
    d->certificate = d->pending;
    return PUBLISH;
}

enum Finding cache(bool inject, const Schedule *s, Trace *t)
{
    Slot slots[MODULES] = {0};
    uint32_t reference[MODULES], completed[MODULES] = {0};
    for (unsigned n = 0; n < MODULES; ++n) {
        uint32_t current = key(n, reference);
        reference[n] = local[n]; /* sequential evaluation without cache keys */
        for (unsigned k = 0; k < n; ++k)
            if (deps[n] & (1u << k)) reference[n] += reference[k];
        slots[n].key = current - (n % 2 == 0); /* half stale after a source edit */
        slots[n].certificate = verify(slots[n].key);
    }
    unsigned done = 0, now = 0;
    for (unsigned i = 0; i < s->count; ++i) {
        Choice c = s->steps[i];
        unsigned n = c.actor;
        enum Outcome result = IDLE;
        now += c.ticks;
        if (!(done & (1u << n)) && (done & deps[n]) == deps[n]) {
            result = turn(slots + n, now, key(n, completed), c.faults, inject);
            if (result == CACHE_HIT || result == PUBLISH) {
                completed[n] = slots[n].certificate;
                done |= 1u << n;
            }
        }
        t->events[t->count++] = (Event){now, result,
            {done, completed[n], slots[n].pending, slots[n].retry_at}};
        if (done == (1u << MODULES) - 1 && completed[MODULES - 1] != reference[MODULES - 1])
            return STALE_PROOF;
    }
    return HOLDS;
}
