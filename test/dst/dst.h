#ifndef BLADE_DST_H
#define BLADE_DST_H

#include <stdbool.h>
#include <stdint.h>

enum Workload { WAL, CACHE };
enum Actor { WRITER, SYNC_A, SYNC_B, SYNC_C, REBOOT };
enum Fault { IO_ERROR = 1, DROP = 2, OOM = 4 };
enum Finding { HOLDS, LOST_PREFIX, STALE_PROOF, INVALID };
enum Outcome {
    IDLE, APPEND, SYNC_START, SYNCED, RECOVER, CACHE_HIT, CACHE_MISS, VERIFY,
    PUBLISH, IO_FAILED, BACKOFF, DROPPED, NO_MEMORY, OUTCOMES
};
enum { STEPS = 64, MODULES = 8 };
typedef struct { uint32_t actor, ticks, faults, value; } Choice;
typedef struct { unsigned count; Choice steps[STEPS]; } Schedule;
/* WAL: end, durable quorum, client ack, tail value.
   Cache: completed mask, actor certificate, pending work, IO retry time. */
typedef struct { uint32_t now, outcome, state[4]; } Event;
typedef struct { unsigned count; Event events[STEPS]; } Trace;

void generate(enum Workload w, uint64_t seed, Schedule *s);
enum Finding run(enum Workload w, bool inject, const Schedule *s, Trace *t);
bool discover(enum Workload w, uint64_t limit, uint64_t *seed, Schedule *s);
void shrink(enum Workload w, Schedule *s);
bool minimal(enum Workload w, const Schedule *s);
enum Finding wal(bool inject, const Schedule *s, Trace *t);
enum Finding cache(bool inject, const Schedule *s, Trace *t);
bool check_dag(void);

/* A closed linear message protocol. Each bit stands for a unique resource. */
enum { ACTORS = 8, CHANNELS = 16, TOKENS = 32 };
typedef struct { unsigned sender, receiver; } Channel;
enum Op { USE, SEND, RECEIVE };
typedef struct { enum Op op; unsigned actor, channel, token; } Action;
typedef struct {
    uint32_t owns[ACTORS];
    unsigned actors, channels, count;
    Channel links[CHANNELS];
    Action code[4 * TOKENS];
} Protocol;
bool linear(const Protocol *p);

/* A call graph and a closed set of named, explicit host assumptions. */
enum Kind { ISA, ASM, FFI, IRQ, MMIO, DMA };
typedef struct {
    enum Kind kind;
    const char *name;
    uint64_t base, bytes;
} Axiom;
typedef struct { uint32_t calls, uses; } Node;
enum { LIMIT = 16 };
typedef struct {
    unsigned nodes, axioms;
    Node graph[LIMIT];
    Axiom trust[LIMIT];
} Graph;
bool manifest(const Graph *g, unsigned root, uint32_t granted, uint32_t *used);
bool check_trust(void);

#endif
