#include "dst.h"

#include <string.h>

/* Tokens in a FIFO are owned by the channel, not by either endpoint. */
bool linear(const Protocol *p)
{
    if (!p->actors || p->actors > ACTORS || p->channels > CHANNELS || p->count > 4 * TOKENS)
        return false;
    uint32_t owned[ACTORS], universe = 0;
    unsigned head[CHANNELS] = {0}, tail[CHANNELS] = {0};
    unsigned fifo[CHANNELS][TOKENS];
    for (unsigned i = 0; i < p->actors; ++i) {
        owned[i] = p->owns[i];
        if (universe & owned[i]) return false;
        universe |= owned[i];
    }
    for (unsigned i = 0; i < p->channels; ++i) {
        Channel c = p->links[i];
        if (c.sender >= p->actors || c.receiver >= p->actors || c.sender == c.receiver)
            return false;
    }
    for (unsigned i = 0; i < p->count; ++i) {
        Action a = p->code[i];
        if (a.actor >= p->actors || a.token >= TOKENS) return false;
        uint32_t mask = UINT32_C(1) << a.token;
        uint32_t *local = owned + a.actor;
        if (a.op == USE) {
            if (!(*local & mask)) return false;
            continue;
        }
        unsigned n = a.channel;
        if (n >= p->channels) return false;
        if (a.op == SEND) {
            if (a.actor != p->links[n].sender || !(*local & mask)) return false;
            *local &= ~mask;
            fifo[n][tail[n]++ % TOKENS] = a.token;
        } else if (a.op == RECEIVE) {
            if (a.actor != p->links[n].receiver || head[n] == tail[n] || (*local & mask) ||
                fifo[n][head[n]++ % TOKENS] != a.token) return false;
            *local |= mask;
        } else return false;
    }
    for (unsigned i = 0; i < p->channels; ++i)
        if (head[i] != tail[i]) return false;
    return true;
}

static bool physical(Axiom a) { return a.kind == MMIO || a.kind == DMA; }

bool manifest(const Graph *g, unsigned root, uint32_t granted, uint32_t *used)
{
    *used = 0;
    if (g->nodes > LIMIT || g->axioms > LIMIT || root >= g->nodes) return false;
    uint32_t todo = 1u << root, seen = 0, needs = 0;
    while (todo) {
        if (todo >> g->nodes) return false;
        unsigned i = 0;
        while (!(todo & (1u << i))) ++i;
        seen |= 1u << i;
        needs |= g->graph[i].uses;
        todo = (todo | g->graph[i].calls) & ~seen;
    }
    if ((needs >> g->axioms) || (needs & ~granted)) return false;
    for (unsigned i = 0; i < g->axioms; ++i) {
        if (!(needs & (1u << i))) continue;
        Axiom a = g->trust[i];
        if (!a.name || !*a.name || (unsigned)a.kind > DMA) return false;
        if (physical(a)) {
            if (!a.bytes || a.bytes - 1 > UINT64_MAX - a.base) return false;
        } else if (a.base || a.bytes) return false;
        for (unsigned j = 0; j < i; ++j) {
            if (!(needs & (1u << j))) continue;
            Axiom b = g->trust[j];
            if (a.kind == b.kind && !strcmp(a.name, b.name)) return false;
            if (physical(a) && physical(b) && a.base <= b.base + (b.bytes - 1) &&
                b.base <= a.base + (a.bytes - 1)) return false;
        }
    }
    *used = needs;
    return true;
}

bool check_trust(void)
{
    /* Scheduler -> workload -> simulated disk -> host memory operations.
       The verifier additionally assumes a fixed instruction semantics. */
    enum { SCHEDULER, LOG_WORK, CACHE_WORK, DISK, PROVER };
    static const Graph g = {
        .nodes = 5, .axioms = 2,
        .graph = {
            [SCHEDULER] = {(1u << LOG_WORK) | (1u << CACHE_WORK), 0},
            [LOG_WORK] = {1u << DISK, 0},
            [CACHE_WORK] = {(1u << DISK) | (1u << PROVER), 0},
            [DISK] = {0, 1}, [PROVER] = {0, 2}
        },
        .trust = {{FFI, "memcpy/memcmp", 0, 0}, {ISA, "word32", 0, 0}}
    };
    uint32_t used;
    return manifest(&g, SCHEDULER, 3, &used) && used == 3;
}
