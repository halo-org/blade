#include "dst.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t checks;
#define CHECK(x) do { \
    ++checks; \
    if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } \
} while (0)

static void ownership(void)
{
    const Protocol ok = {
        .actors = 2, .channels = 2, .owns = {3, 0}, .links = {{0, 1}, {1, 0}},
        .count = 8, .code = {
            {SEND, 0, 0, 1}, {SEND, 0, 0, 0}, {RECEIVE, 1, 0, 1}, {USE, 1, 0, 1},
            {RECEIVE, 1, 0, 0}, {SEND, 1, 1, 1}, {RECEIVE, 0, 1, 1}, {USE, 0, 0, 1}
        }
    };
    CHECK(check_dag() && linear(&ok));
    Protocol p;
#define BAD(edit) do { p = ok; edit; CHECK(!linear(&p)); } while (0)
    BAD(p.owns[1] = 2);               /* aliased owner */
    BAD(p.code[1].token = 1);         /* duplicate send */
    BAD(p.code[2].token = 0);         /* reordered receive */
    BAD(p.code[3].actor = 0);         /* use after send */
    BAD(p.code[5].channel = 0);       /* wrong direction */
    BAD(p.links[1].receiver = 1);
    BAD(p.links[1].sender = 2);
    BAD(p.code[4].actor = ACTORS);
    BAD(p.code[1].token = TOKENS);
    BAD(p.code[0].op = RECEIVE);
    BAD(p.count = 6);                 /* token still in flight */
#undef BAD
}

/* Probe both endpoints at every cut of a full FIFO handoff, including
   token 31. A token in transit must be unavailable to both actors. */
static void ownership_cuts(void)
{
    Protocol p = {.actors = 2, .channels = 1, .owns = {UINT32_MAX, 0},
                  .links = {{0, 1}}, .count = 2 * TOKENS + 1};
    unsigned probes = 0;
    for (unsigned cut = 0; cut < p.count; ++cut) {
        for (unsigned i = 0; i < 2 * TOKENS; ++i)
            p.code[i + (i >= cut)] = i < TOKENS ? (Action){SEND, 0, 0, i}
                                                : (Action){RECEIVE, 1, 0, i - TOKENS};
        for (unsigned actor = 0; actor < 2; ++actor) {
            for (unsigned t = 0; t < TOKENS; ++t) {
                p.code[cut] = (Action){USE, actor, 0, t};
                CHECK(linear(&p) == (actor ? cut > TOKENS + t : cut <= t));
                ++probes;
            }
        }
    }
    printf("ownership_probes=%u\n", probes);
}

static void trust(void)
{
    Graph g = {
        .nodes = 4, .axioms = 4,
        .graph = {{2, 0}, {4, 1}, {2, 6}, {0, 8}}, /* cycle; node 3 unreachable */
        .trust = {{ISA, "x86", 0, 0}, {MMIO, "nic", 0x1000, 256},
                  {DMA, "nic", 0x1100, 256}, {IRQ, "nic", 0, 0}}
    };
    uint32_t used;
    CHECK(check_trust());
    CHECK(manifest(&g, 0, 15, &used) && used == 7);
    CHECK(manifest(&g, 3, 8, &used) && used == 8);
    CHECK(!manifest(&g, 0, 3, &used) && !used); /* transitive DMA denied */
    CHECK(!manifest(&g, 4, 15, &used));
    Graph t;
#define BAD(edit) do { t = g; edit; CHECK(!manifest(&t, 0, 15, &used) && !used); } while (0)
    BAD(t.graph[1].calls |= 16);
    BAD(t.graph[2].uses |= 16);
    BAD(t.trust[1].bytes = 0);
    BAD(t.trust[2].base--);                /* one byte of overlap */
    BAD(t.trust[2].base = UINT64_MAX);
    BAD(t.trust[0].bytes = 1);
    BAD(t.trust[1].name = NULL);
    BAD(t.trust[1].kind = DMA);            /* same identity, different range */
#undef BAD
    g.trust[2].base = UINT64_MAX - 255;
    CHECK(manifest(&g, 0, 7, &used));
}

static void invalid(void)
{
    Schedule s = {.count = STEPS + 1};
    Trace t;
    CHECK(run(WAL, true, &s, &t) == INVALID);
    s.count = 1;
    CHECK(run(WAL, false, &s, &t) == INVALID); /* ticks == 0 */
    s.steps[0] = (Choice){MODULES, 1, 0, 0};
    CHECK(run(CACHE, false, &s, &t) == INVALID);
    s.steps[0] = (Choice){0, 1, 8, 0};
    CHECK(run(CACHE, false, &s, &t) == INVALID && !minimal(CACHE, &s));
    s.count = 0;
    CHECK(run(WAL, true, &s, &t) == HOLDS && !t.count);
}

/* Exhaust the choice envelope before executing a single turn. Even a
   malformed last choice must invalidate a prefix with an early finding.
   With at most 64 ticks of size four, a clock wrap is never admissible. */
static void invalid_choices(void)
{
    unsigned rejected = 0;
    for (unsigned w = WAL; w <= CACHE; ++w) {
        Schedule s;
        Trace t;
        generate(w, w == WAL ? 32 : 4, &s);
        CHECK(run(w, false, &s, &t) == HOLDS && t.count == STEPS);
        for (unsigned i = 0; i < STEPS; ++i) {
            Choice good = s.steps[i];
            Choice bad[] = {{w == WAL ? REBOOT+1 : MODULES, good.ticks, good.faults, good.value},
                            {good.actor, 0, good.faults, good.value},
                            {good.actor, 5, good.faults, good.value},
                            {good.actor, UINT32_MAX-i, good.faults, good.value},
                            {good.actor, good.ticks, good.faults | (1u << (3+i%29)), good.value}};
            for (unsigned j = 0; j < sizeof bad / sizeof *bad; ++j) {
                s.steps[i] = bad[j];
                for (unsigned bug = 0; bug < 2; ++bug) {
                    t.count = STEPS;
                    CHECK(run(w, bug, &s, &t) == INVALID && t.count == 0);
                    ++rejected;
                }
            }
            s.steps[i] = good;
        }
    }
    CHECK(rejected == 4*5*STEPS);
    printf("invalid_choices=%u\n", rejected);
}

/* Fill both FIFOs in turn. The second receiver must see exactly the
   tokens from the first, even though they return in a different order. */
static void round_trip_tokens(void)
{
    Protocol p = {.actors=3, .channels=2, .links={{0,1},{1,2}},
                  .owns={UINT32_MAX}, .count=4*TOKENS};
    unsigned rejected = 0;
    for (unsigned stride = 1; stride < TOKENS; stride += 2)
    for (unsigned offset = 0; offset < TOKENS; ++offset) {
        for (unsigned i = 0; i < TOKENS; ++i) {
            unsigned a = (i*stride+offset)%TOKENS, b = TOKENS-1-a;
            p.code[i] = (Action){SEND, 0, 0, a};
            p.code[TOKENS+i] = (Action){RECEIVE, 1, 0, a};
            p.code[2*TOKENS+i] = (Action){SEND, 1, 1, b};
            p.code[3*TOKENS+i] = (Action){RECEIVE, 2, 1, b};
        }
        CHECK(linear(&p));
        for (unsigned i = 0; i < p.count; ++i) {
            Action original = p.code[i];
            p.code[i].token ^= 1;
            CHECK(!linear(&p));
            p.code[i] = original;
            p.code[i].channel ^= 1;
            CHECK(!linear(&p));
            p.code[i] = original;
            rejected += 2;
        }
        CHECK(linear(&p));
    }
    CHECK(rejected == 131072);
    printf("fifo_rejected=%u\n", rejected);
}

static void replication(void)
{
    Schedule s = {9, {
        {WRITER, 1, 0, 42}, {SYNC_A, 1, 0, 0}, {SYNC_A, 1, 0, 0},
        {SYNC_B, 1, 0, 0}, {SYNC_B, 1, DROP, 0}, {SYNC_B, 1, 0, 0},
        {WRITER, 1, 0, 13}, {REBOOT, 1, 0, 0}, {REBOOT, 1, 0, 0}
    }};
    Trace t;
    CHECK(run(WAL, false, &s, &t) == HOLDS);
    CHECK(t.events[2].state[1] == 0); /* one disk is not a quorum */
    CHECK(t.events[4].state[1] == 1 && t.events[4].state[2] == 0);
    CHECK(t.events[5].state[2] == 1 && t.events[6].state[0] == 2);
    CHECK(t.events[8].state[0] == 1 && t.events[8].state[3] == 42);
}

/* A delayed disk submitted one record. A faster disk submitted two. A
   successful retry cannot acknowledge two, even at the backoff boundary. */
static void retry_case(unsigned slow, unsigned fast, unsigned ticks, bool drop)
{
    Schedule s = {6, {
        {WRITER, 1, 0, 42}, {slow, 1, 0, 0}, {WRITER, 1, 0, 13},
        {fast, 1, 0, 0}, {fast, 1, 0, 0}, {slow, 1, IO_ERROR, 0}
    }};
    if (ticks == 1) s.steps[s.count++] = (Choice){slow, 1, 0, 0};
    unsigned retry = s.count;
    s.steps[s.count++] = (Choice){slow, ticks, drop ? DROP : 0, 0};
    s.steps[s.count++] = (Choice){REBOOT, 1, 0, 0};
    Trace trace;
    CHECK(run(WAL, false, &s, &trace) == HOLDS && trace.count == s.count);
    CHECK(trace.events[5].outcome == IO_FAILED);
    if (ticks == 1) CHECK(trace.events[6].outcome == BACKOFF);
    Event completion = trace.events[retry], recovered = trace.events[retry+1];
    CHECK(completion.outcome == (drop ? DROPPED : SYNCED));
    CHECK(completion.state[0] == 2 && completion.state[1] == 1);
    CHECK(completion.state[2] == !drop && completion.state[3] == 13);
    CHECK(recovered.outcome == RECOVER && recovered.state[0] == 1);
    CHECK(recovered.state[1] == 1 && recovered.state[2] == !drop);
    CHECK(recovered.state[3] == 42);
    CHECK(run(WAL, true, &s, &trace) == (drop ? HOLDS : LOST_PREFIX));
}

static void retry_quorum(void)
{
    unsigned cases = 0;
    for (unsigned slow = SYNC_A; slow <= SYNC_C; ++slow) {
        for (unsigned fast = SYNC_A; fast <= SYNC_C; ++fast) {
            if (slow == fast) continue;
            for (unsigned ticks = 1; ticks <= 4; ++ticks) {
                retry_case(slow, fast, ticks, false);
                retry_case(slow, fast, ticks, true);
                cases += 2;
            }
        }
    }
    printf("wal_retry_cases=%u\n", cases);
}

/* Check each certificate when it becomes visible, not just the final root.
   The three intermediate totals use adjacent pairs of source costs. */
static void check_certificate(unsigned module, unsigned before, Event event)
{
    static const unsigned cost[MODULES] = {3, 7, 11, 13, 15, 24, 28, 76};
    unsigned bit = 1u << module;
    unsigned required = module < 4 ? 0 : module == MODULES - 1 ? 0x70 : 3u << (module - 4);
    bool ready = (before & required) == required && !(before & bit);
    CHECK((event.outcome != IDLE) == ready);
    if (event.outcome == PUBLISH || event.outcome == CACHE_HIT) {
        CHECK((event.outcome == CACHE_HIT) == (module % 2 == 1));
        before |= bit;
    }
    CHECK(event.state[0] == before);
    CHECK(event.state[1] == ((before & bit) ? cost[module] : 0));
    if (event.outcome == VERIFY || event.outcome == PUBLISH)
        CHECK(event.state[2] == cost[module]);
}

static void parallel_cache(void)
{
    for (unsigned reverse = 0; reverse < 2; ++reverse) {
        Schedule s = {.count = STEPS};
        for (unsigned i = 0; i < STEPS; ++i) {
            unsigned actor = (reverse ? STEPS - i - 1 : i) % MODULES;
            s.steps[i] = (Choice){actor, 1, 0, 0};
        }
        Trace t;
        CHECK(run(CACHE, false, &s, &t) == HOLDS);
        Event root = t.events[STEPS - (reverse ? MODULES : 1)];
        CHECK(root.state[0] == 255 && root.state[1] == 76);
    }
}

/* Probe lookup and write-back with every simultaneous fault, before, at
   and after the retry deadline. A dropped lookup is still pending. An OOM
   only matters during the intervening build, which performs no I/O. */
static void cache_retry(unsigned ticks, unsigned faults)
{
    Schedule s = {0};
    Trace expected = {0};
    unsigned now = 0;
    for (unsigned phase = 0; phase < 2; ++phase) {
        enum Outcome success = phase ? PUBLISH : CACHE_MISS;
        const enum Outcome probe[] = {success, IO_FAILED, DROPPED, IO_FAILED};
        unsigned work = phase ? 3 : 0;
        unsigned deadline = now + 3;
        s.steps[s.count++] = (Choice){0, 1, IO_ERROR | DROP, 0};
        expected.events[expected.count++] = (Event){++now, IO_FAILED, {0, 0, work, deadline}};
        s.steps[s.count++] = (Choice){0, ticks, faults, 0};
        now += ticks;
        enum Outcome result = ticks == 1 ? BACKOFF : probe[faults & (IO_ERROR | DROP)];
        if (result == IO_FAILED) deadline = now + 2;
        if (result != success) {
            expected.events[expected.count++] = (Event){now, result, {0, 0, work, deadline}};
            s.steps[s.count++] = (Choice){0, 2, 0, 0};
            now += 2;
        }
        if (phase) {
            expected.events[expected.count++] = (Event){now, PUBLISH, {1, 3, 3, deadline}};
            break;
        }
        expected.events[expected.count++] = (Event){now, CACHE_MISS, {0}};
        s.steps[s.count++] = (Choice){0, 1, faults, 0};
        if (faults & OOM) {
            expected.events[expected.count++] = (Event){++now, NO_MEMORY, {0}};
            s.steps[s.count++] = (Choice){0, 1, 0, 0};
        }
        expected.events[expected.count++] = (Event){++now, VERIFY, {0, 0, 3, 0}};
    }
    CHECK(s.count == expected.count);
    /* Every replay starts from the same empty clock, even after a longer
       prefix published its certificate. Do not compare unused tail bytes. */
    for (;;) {
        Trace t;
        CHECK(run(CACHE, false, &s, &t) == HOLDS && t.count == s.count);
        CHECK(!memcmp(t.events, expected.events, t.count * sizeof(Event)));
        if (!s.count) break;
        --s.count;
    }
}

/* Crash with a dropped quorum reply, a later uncommitted value, and a
   third disk waiting to retry that value. Recovery must cancel the retry
   and repair all three disks before the replacement write is accepted. */
static void crash_retry(unsigned slow, unsigned fast, unsigned ticks)
{
    unsigned third = SYNC_A + SYNC_B + SYNC_C - slow - fast;
    Schedule s = {16, {
        {WRITER, 1, 0, UINT32_MAX}, {slow, 1, 0, 0}, {fast, 1, 0, 0},
        {slow, 1, DROP, 0}, {fast, 1, 0, 0}, {WRITER, 1, 0, 99},
        {third, 1, 0, 0}, {third, 1, IO_ERROR, 0}, {REBOOT, ticks, 0, 0},
        {third, 1, 0, 0}, {WRITER, 1, 0, 17}, {third, 1, 0, 0},
        {third, 1, 0, 0}, {slow, 1, 0, 0}, {slow, 1, 0, 0}, {REBOOT, 1, 0, 0}
    }};
    Trace a, b;
    CHECK(run(WAL, false, &s, &a) == HOLDS && a.count == s.count);
    CHECK(run(WAL, true, &s, &b) == HOLDS && b.count == a.count);
    CHECK(!memcmp(a.events, b.events, a.count * sizeof(Event)));
    CHECK(a.events[4].state[1] == 1 && a.events[4].state[2] == 0);
    CHECK(a.events[7].outcome == IO_FAILED && a.events[7].state[3] == 99);
    Event restore = a.events[8], idle = a.events[9], last = a.events[15];
    CHECK(restore.now == 8 + ticks && restore.outcome == RECOVER);
    CHECK(restore.state[0] == 1 && restore.state[2] == 0 && restore.state[3] == UINT32_MAX);
    CHECK(idle.outcome == IDLE && idle.state[1] == 1 && idle.state[2] == 1);
    CHECK(last.now == 15 + ticks && last.outcome == RECOVER);
    CHECK(last.state[0] == 2 && last.state[1] == 2 && last.state[2] == 2 && last.state[3] == 17);
}

static void retry_clocks(void)
{
    unsigned cases = 0;
    for (unsigned ticks = 1; ticks <= 4; ++ticks) {
        for (unsigned faults = 0; faults < 8; ++faults) {
            cache_retry(ticks, faults);
            ++cases;
        }
        for (unsigned a = SYNC_A; a <= SYNC_C; ++a)
            for (unsigned b = SYNC_A; b <= SYNC_C; ++b)
                if (a != b) {
                    crash_retry(a, b, ticks);
                    ++cases;
                }
    }
    printf("fault_clock_cases=%u\n", cases);
}

/* Count votes for each prefix of up to five records directly, keeping
   durable bytes separate from notifications that reached us. */
static unsigned votes(const unsigned lengths[3])
{
    for (unsigned n = 5; n; --n) {
        unsigned count = 0;
        for (unsigned i = 0; i < 3; ++i) count += lengths[i] >= n;
        if (count >= 2) return n;
    }
    return 0;
}

/* Recover after each prefix of three out-of-order completions. Disk i
   submitted exactly i+1 records. */
static unsigned completion_order(const unsigned order[3], unsigned failed,
                                 unsigned dropped, unsigned delay)
{
    static const uint32_t last[] = {0, UINT32_MAX, 0, 0x80000000};
    Schedule s = {0};
    for (unsigned i = 0; i < 3; ++i) {
        s.steps[s.count++] = (Choice){WRITER, 1, 0, last[i+1]};
        s.steps[s.count++] = (Choice){SYNC_A+i, 1, 0, 0};
    }
    unsigned durable[3] = {0}, reported[2][3] = {{0}}, losses = 0;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned disk = order[i], actor = SYNC_A+disk;
        bool retry = (failed >> disk) & 1, drop = (dropped >> disk) & 1;
        unsigned start = s.count;
        if (retry) {
            s.steps[s.count++] = (Choice){actor, 1, IO_ERROR | DROP, 0};
            if (delay == 1) s.steps[s.count++] = (Choice){actor, 1, 0, 0};
        }
        s.steps[s.count++] = (Choice){actor, delay, drop ? DROP : 0, 0};
        durable[disk] = disk+1;
        if (!drop) {
            reported[0][disk] = disk+1;
            reported[1][disk] = retry ? 3 : disk+1;
        }
        unsigned prefix = votes(durable), now = 0;
        for (unsigned k = 0; k < s.count; ++k) now += s.steps[k].ticks;
        Schedule cut = s;
        cut.steps[cut.count++] = (Choice){REBOOT, 1, 0, 0};
        for (unsigned inject = 0; inject < 2; ++inject) {
            unsigned ack = votes(reported[inject]);
            CHECK(inject || ack <= prefix);
            Trace t;
            enum Finding expected = ack > prefix ? LOST_PREFIX : HOLDS;
            CHECK(run(WAL, inject, &cut, &t) == expected && t.count == cut.count);
            losses += expected == LOST_PREFIX;
            if (retry) CHECK(t.events[start].outcome == IO_FAILED);
            if (retry && delay == 1) CHECK(t.events[start+1].outcome == BACKOFF);
            Event done = {now, drop ? DROPPED : SYNCED, {3, prefix, ack, last[3]}};
            Event boot = {now+1, RECOVER, {prefix, prefix, ack, last[prefix]}};
            CHECK(!memcmp(t.events+s.count-1, &done, sizeof done));
            CHECK(!memcmp(t.events+s.count, &boot, sizeof boot));
        }
    }
    return losses;
}

static void reordered_syncs(void)
{
    unsigned cases = 0, losses = 0;
    for (unsigned a = 0; a < 3; ++a) {
        for (unsigned b = 0; b < 3; ++b) {
            if (a == b) continue;
            const unsigned order[] = {a, b, 3-a-b};
            for (unsigned masks = 0; masks < 64; ++masks)
                for (unsigned delay = 1; delay <= 4; ++delay) {
                    losses += completion_order(order, masks & 7, masks >> 3, delay);
                    cases += 3;
                }
        }
    }
    CHECK(cases == 4608 && losses == 576);
    printf("wal_recovery_cuts=%u injected_prefix_losses=%u\n", cases, losses);
}

/* Keep the expected client and disk frontiers in the schedule itself.
   Each disk consumes its own 1..4 ticks per turn on the shared clock.
   Reboot a copy after EVERY event, including submissions and backoffs,
   without clearing the pending work on the continuing path. */
typedef struct {
    Schedule schedule;
    Event expected[2][STEPS];
    unsigned ticks[REBOOT+1], now, losses;
    bool replaced, new_tail;
} Partition;

static void turn(Partition *p, unsigned actor, unsigned faults, enum Outcome outcome,
                 unsigned end, unsigned durable, unsigned ack, unsigned injected)
{
    const uint32_t values[] = {0, UINT32_MAX, p->replaced ? 22u : 0x80000000u,
                               p->new_tail ? 333u : 33u, p->new_tail ? 444u : 44u};
    unsigned i = p->schedule.count, dt = p->ticks[actor];
    CHECK(i+1 < STEPS && ack <= durable && durable <= end && end <= 4);
    p->now += dt;
    p->schedule.steps[i] = (Choice){actor, dt, faults, actor == WRITER ? values[end] : 0};
    ++p->schedule.count;
    Schedule cut = p->schedule;
    cut.steps[cut.count++] = (Choice){REBOOT, 1, 0, 0};
    for (unsigned bug = 0; bug < 2; ++bug) {
        unsigned reported = bug ? injected : ack;
        p->expected[bug][i] = (Event){p->now, outcome, {end, durable, reported, values[end]}};
        p->expected[bug][i+1] = (Event){p->now+1, RECOVER,
            {durable, durable, reported, values[durable]}};
        enum Finding want = reported > durable ? LOST_PREFIX : HOLDS;
        Trace t;
        CHECK(run(WAL, bug, &cut, &t) == want && t.count == cut.count);
        CHECK(!memcmp(t.events, p->expected[bug], t.count * sizeof(Event)));
        p->losses += want == LOST_PREFIX;
    }
}

static void partitions(void)
{
    unsigned cases = 0, losses = 0, cuts = 0;
    for (unsigned a = SYNC_A; a <= SYNC_C; ++a)
    for (unsigned b = SYNC_A; b <= SYNC_C; ++b) if (a != b)
    for (unsigned blocked = 1; blocked < 7; ++blocked)
    for (unsigned clocks = 0; clocks < 64; ++clocks)
    for (unsigned delay = 0; delay < 2; ++delay) {
        unsigned c = SYNC_A + SYNC_B + SYNC_C - a - b;
        unsigned order[] = {a,b,c}, replies = 0;
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        for (unsigned i = 0; i < 3; ++i) {
            p.ticks[order[i]] = 1 + ((clocks >> (2*i)) & 3);
            turn(&p, order[i], 0, SYNC_START, 1, 0, 0, 0);
        }
        /* One or two disks are persistently cut off from the client,
           not from storage. Heal in reverse order with no new write. */
        for (unsigned i = 0; i < 3; ++i) {
            bool missing = (blocked >> i) & 1;
            replies += !missing;
            turn(&p, order[i], missing ? DROP : 0, missing ? DROPPED : SYNCED,
                 1, i >= 1, replies >= 2, replies >= 2);
        }
        for (unsigned i = 0; i < 3; ++i) if ((blocked >> i) & 1)
            turn(&p, order[i], DROP, DROPPED, 1, 1, replies >= 2, replies >= 2);
        for (unsigned i = 3; i; --i) if ((blocked >> (i-1)) & 1) {
            ++replies;
            turn(&p, order[i-1], 0, SYNCED, 1, 1, replies >= 2, replies >= 2);
        }

        /* B persists three before A persists two. The injected retry
           can over-ack only after B replies and before C persists. */
        turn(&p, WRITER, 0, APPEND, 2, 1, 1, 1);
        turn(&p, a, 0, SYNC_START, 2, 1, 1, 1);
        turn(&p, WRITER, 0, APPEND, 3, 1, 1, 1);
        turn(&p, b, 0, SYNC_START, 3, 1, 1, 1);
        turn(&p, c, 0, SYNC_START, 3, 1, 1, 1);
        turn(&p, b, delay ? DROP : 0, delay ? DROPPED : SYNCED, 3, 1, 1, 1);
        turn(&p, a, IO_ERROR, IO_FAILED, 3, 1, 1, 1);
        if (p.ticks[a] == 1) turn(&p, a, 0, BACKOFF, 3, 1, 1, 1);
        turn(&p, a, 0, SYNCED, 3, 2, delay ? 1 : 2, delay ? 1 : 3);
        if (delay) turn(&p, b, 0, SYNCED, 3, 2, 2, 3);
        turn(&p, c, DROP, DROPPED, 3, 3, 2, 3);
        turn(&p, c, 0, SYNCED, 3, 3, 3, 3);
        turn(&p, WRITER, 0, APPEND, 4, 3, 3, 3);
        turn(&p, a, 0, SYNC_START, 4, 3, 3, 3);
        turn(&p, REBOOT, 0, RECOVER, 3, 3, 3, 3);
        turn(&p, a, 0, IDLE, 3, 3, 3, 3);
        CHECK(p.losses == 1);
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 4608 && losses == cases && cuts == 114048);
    printf("wal_partitions=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

/* Crash during a failed sync, replace an abandoned record at the same
   index and crash again after rejoining. One mask bit per completion
   on either side of the crash: a reply lost on the old log says nothing
   about delivery after the disks have been repaired. */
static void replace_tail(void)
{
    unsigned cases = 0, losses = 0, cuts = 0;
    for (unsigned a = SYNC_A; a <= SYNC_C; ++a)
    for (unsigned b = SYNC_A; b <= SYNC_C; ++b) if (a != b)
    for (unsigned mask = 0; mask < 16; ++mask)
    for (unsigned clocks = 0; clocks < 64; ++clocks) {
        unsigned c = SYNC_A + SYNC_B + SYNC_C - a - b;
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        p.ticks[a] = 1 + (clocks & 3);
        p.ticks[b] = 1 + ((clocks >> 2) & 3);
        p.ticks[c] = 1 + (clocks >> 4);
        unsigned old = !(mask & 3);
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        turn(&p, a, 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, b, 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, a, mask & 1 ? DROP : 0, mask & 1 ? DROPPED : SYNCED, 1, 0, 0, 0);
        turn(&p, b, mask & 2 ? DROP : 0, mask & 2 ? DROPPED : SYNCED, 1, 1, old, old);
        turn(&p, WRITER, 0, APPEND, 2, 1, old, old);
        turn(&p, b, 0, SYNC_START, 2, 1, old, old);
        turn(&p, b, DROP, DROPPED, 2, 1, old, old);
        turn(&p, c, 0, SYNC_START, 2, 1, old, old);
        turn(&p, c, IO_ERROR, IO_FAILED, 2, 1, old, old);
        /* Durable lengths are now (1,2,0). The first sync after recovery
           must see all three at one and no unfinished retry or reply. */
        turn(&p, REBOOT, 0, RECOVER, 1, 1, old, old);
        turn(&p, c, 0, IDLE, 1, 1, 1, 1);
        turn(&p, b, 0, IDLE, 1, 1, 1, 1);
        turn(&p, a, 0, IDLE, 1, 1, 1, 1);

        p.replaced = true;
        turn(&p, WRITER, 0, APPEND, 2, 1, 1, 1);
        turn(&p, c, 0, SYNC_START, 2, 1, 1, 1);
        turn(&p, WRITER, 0, APPEND, 3, 1, 1, 1);
        turn(&p, a, 0, SYNC_START, 3, 1, 1, 1);
        turn(&p, a, mask & 4 ? DROP : 0, mask & 4 ? DROPPED : SYNCED, 3, 1, 1, 1);
        turn(&p, c, IO_ERROR, IO_FAILED, 3, 1, 1, 1);
        if (p.ticks[c] == 1) turn(&p, c, 0, BACKOFF, 3, 1, 1, 1);
        /* If both replies arrive, the mutant exposes record three before
           a quorum has it. Otherwise even the mutant must stay at one. */
        unsigned ack = mask & 12 ? 1 : 2, injected = mask & 12 ? 1 : 3;
        turn(&p, c, mask & 8 ? DROP : 0, mask & 8 ? DROPPED : SYNCED, 3, 2, ack, injected);
        turn(&p, b, 0, SYNC_START, 3, 2, ack, injected);
        turn(&p, b, DROP, DROPPED, 3, 3, ack, injected);
        turn(&p, REBOOT, 0, RECOVER, 3, 3, ack, injected);
        turn(&p, c, 0, IDLE, 3, 3, 3, 3);
        CHECK(p.losses == (mask & 12 ? 0u : 2u));
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 6144 && cuts == 155136 && losses == 3072);
    printf("wal_replacements=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

/* A and B each retry a different snapshot while C has a third. Before
   either retry completes the writer appends a fourth record. The faulty
   retry can now acknowledge a prefix that not even one disk contains.
   Supersede both stalled replies with fresh submissions before reboot. */
static void overlapping_retries(void)
{
    unsigned cases = 0, losses = 0, cuts = 0;
    for (unsigned a = SYNC_A; a <= SYNC_C; ++a)
    for (unsigned b = SYNC_A; b <= SYNC_C; ++b) if (a != b)
    for (unsigned drops = 0; drops < 32; ++drops)
    for (unsigned clocks = 0; clocks < 64; ++clocks) {
        unsigned c = SYNC_A + SYNC_B + SYNC_C - a - b;
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        p.ticks[a] = 1 + (clocks & 3);
        p.ticks[b] = 1 + ((clocks >> 2) & 3);
        p.ticks[c] = 1 + (clocks >> 4);
        unsigned actors[] = {a, b, c};
        for (unsigned i = 0; i < 3; ++i) {
            turn(&p, WRITER, 0, APPEND, i+1, 0, 0, 0);
            turn(&p, actors[i], 0, SYNC_START, i+1, 0, 0, 0);
        }
        turn(&p, a, IO_ERROR, IO_FAILED, 3, 0, 0, 0);
        if (p.ticks[a] == 1) turn(&p, a, DROP, BACKOFF, 3, 0, 0, 0);
        turn(&p, a, IO_ERROR | DROP, IO_FAILED, 3, 0, 0, 0);
        turn(&p, b, IO_ERROR, IO_FAILED, 3, 0, 0, 0);
        turn(&p, WRITER, 0, APPEND, 4, 0, 0, 0);

        /* Each completion advances one disk. A dropped notification
           leaves that disk's last visible reply intact. */
        const unsigned order[] = {2, 0, 1, 1, 0}, disk[] = {3, 1, 2, 4, 4};
        unsigned durable[3] = {0}, replies[3] = {0}, injected[3] = {0};
        unsigned ack = 0, bad = 0;
        for (unsigned i = 0; i < 5; ++i) {
            if (i == 3) {
                turn(&p, a, 0, SYNC_START, 4, 2, ack, bad);
                turn(&p, b, 0, SYNC_START, 4, 2, ack, bad);
            }
            unsigned id = order[i];
            bool drop = (drops >> i) & 1;
            durable[id] = disk[i];
            if (!drop) {
                replies[id] = disk[i];
                injected[id] = id == 2 ? 3 : 4;
            }
            ack = votes(replies);
            bad = votes(injected);
            turn(&p, actors[id], drop ? DROP : 0, drop ? DROPPED : SYNCED,
                 4, votes(durable), ack, bad);
        }
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, c, 0, IDLE, 4, 4, 4, 4);
        turn(&p, REBOOT, 0, RECOVER, 4, 4, 4, 4);
        /* The first pair can over-ack once. A majority remains exposed
           across both fresh submissions. At durable length three only
           two replies for four can still lose data. */
        unsigned delivered = !(drops & 1) + !(drops & 2) + !(drops & 4);
        unsigned both = !(drops & 2) && (drops & 12) != 12;
        CHECK(p.losses == !(drops & 3) + 3u * (delivered >= 2) + both);
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 12288 && cuts == 248832 && losses == 26112);
    printf("wal_overlap=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

/* A restart repairs the replicas but does not deliver their replies.
   Consecutive restarts and failed writes must leave the old client
   frontier intact until a disk actually takes a turn. Probe every
   combination of writer faults on either side of that boundary. */
static void restart_barriers(void)
{
    const enum Outcome denied[] = {APPEND, IO_FAILED, DROPPED, DROPPED,
                                    NO_MEMORY, NO_MEMORY, DROPPED, DROPPED};
    unsigned cases = 0, losses = 0, cuts = 0;
    for (unsigned a = SYNC_A; a <= SYNC_C; ++a)
    for (unsigned b = SYNC_A; b <= SYNC_C; ++b) if (a != b)
    for (unsigned fault = 1; fault < 8; ++fault)
    for (unsigned drops = 0; drops < 8; ++drops)
    for (unsigned clocks = 0; clocks < 64; ++clocks) {
        unsigned c = SYNC_A + SYNC_B + SYNC_C - a - b;
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        p.ticks[a] = 1 + (clocks & 3);
        p.ticks[b] = 1 + ((clocks >> 2) & 3);
        p.ticks[c] = 1 + (clocks >> 4);
        unsigned old = !(drops & 3);
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        turn(&p, a, 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, b, 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, a, IO_ERROR, IO_FAILED, 1, 0, 0, 0);
        turn(&p, b, IO_ERROR | DROP, IO_FAILED, 1, 0, 0, 0);
        turn(&p, WRITER, fault, denied[fault], 1, 0, 0, 0);
        turn(&p, a, drops & 1 ? DROP : 0, drops & 1 ? DROPPED : SYNCED, 1, 0, 0, 0);
        turn(&p, b, drops & 2 ? DROP : 0, drops & 2 ? DROPPED : SYNCED, 1, 1, old, old);
        turn(&p, WRITER, 0, APPEND, 2, 1, old, old);
        turn(&p, c, 0, SYNC_START, 2, 1, old, old);
        turn(&p, c, DROP, DROPPED, 2, 1, old, old);
        turn(&p, a, 0, SYNC_START, 2, 1, old, old);
        turn(&p, a, IO_ERROR, IO_FAILED, 2, 1, old, old);
        turn(&p, REBOOT, 0, RECOVER, 1, 1, old, old);
        turn(&p, WRITER, fault, denied[fault], 1, 1, old, old);
        turn(&p, REBOOT, 0, RECOVER, 1, 1, old, old);

        p.replaced = true;
        turn(&p, WRITER, 0, APPEND, 2, 1, old, old);
        turn(&p, a, 0, SYNC_START, 2, 1, 1, 1);
        turn(&p, a, IO_ERROR, IO_FAILED, 2, 1, 1, 1);
        turn(&p, WRITER, 0, APPEND, 3, 1, 1, 1);
        turn(&p, b, 0, SYNC_START, 3, 1, 1, 1);
        turn(&p, b, drops & 4 ? DROP : 0, drops & 4 ? DROPPED : SYNCED, 3, 1, 1, 1);
        unsigned ack = drops & 4 ? 1 : 2, bad = drops & 4 ? 1 : 3;
        turn(&p, a, 0, SYNCED, 3, 2, ack, bad);
        turn(&p, WRITER, fault, denied[fault], 3, 2, ack, bad);
        turn(&p, c, 0, SYNC_START, 3, 2, ack, bad);
        turn(&p, c, IO_ERROR | DROP, IO_FAILED, 3, 2, ack, bad);
        if (p.ticks[c] == 1) turn(&p, c, 0, BACKOFF, 3, 2, ack, bad);
        turn(&p, c, DROP, DROPPED, 3, 3, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 3, 3, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 3, 3, ack, bad);
        turn(&p, a, 0, IDLE, 3, 3, 3, 3);
        CHECK(p.losses == (drops & 4 ? 0u : 4u + (p.ticks[c] == 1)));
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 21504 && cuts == 650496 && losses == 45696);
    printf("restart_barriers=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

static const unsigned permutations[][3] = {
    {0,1,2}, {0,2,1}, {1,0,2}, {1,2,0}, {2,0,1}, {2,1,0}
};

/* A crash cancels two outstanding syncs and replaces the second record.
   Submit distinct cutoffs after recovery, then finish in the opposite
   order. A lost completion persists the cutoff without advancing the
   reply. The injected retry instead reports the live four-record tail. */
static void reordered_epochs(void)
{
    unsigned cases = 0, cuts = 0, losses = 0;
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned clocks = 0; clocks < 16; ++clocks)
    for (unsigned drops = 0; drops < 64; ++drops) {
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        unsigned disk[3], stored[3] = {0}, replies[3] = {0}, injected[3] = {1,1,1};
        for (unsigned i = 0; i < 3; ++i) disk[i] = SYNC_A + permutations[submit][i];
        p.ticks[disk[0]] = 1;
        p.ticks[disk[1]] = 1 + (clocks & 3);
        p.ticks[disk[2]] = 1 + (clocks >> 2);
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        turn(&p, disk[0], 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, disk[1], 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, WRITER, 0, APPEND, 2, 0, 0, 0);
        turn(&p, disk[2], 0, SYNC_START, 2, 0, 0, 0);
        turn(&p, disk[2], IO_ERROR | DROP, IO_FAILED, 2, 0, 0, 0);
        if (p.ticks[disk[2]] == 1) turn(&p, disk[2], DROP, BACKOFF, 2, 0, 0, 0);
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = permutations[finish][i];
            bool lost = drops & (1u << j);
            stored[j] = j == 2 ? 2 : 1;
            if (!lost) replies[j] = stored[j];
            turn(&p, disk[j], lost ? DROP : 0, lost ? DROPPED : SYNCED,
                 2, votes(stored), votes(replies), votes(replies));
        }
        unsigned old = votes(replies);
        for (unsigned i = 0; i < 2; ++i) {
            turn(&p, disk[i], 0, SYNC_START, 2, 1, old, old);
            turn(&p, disk[i], IO_ERROR, IO_FAILED, 2, 1, old, old);
        }
        turn(&p, REBOOT, 0, RECOVER, 1, 1, old, old);
        p.replaced = true;
        for (unsigned i = 0; i < 3; ++i) {
            unsigned ack = i ? 1 : old;
            turn(&p, WRITER, 0, APPEND, i+2, 1, ack, ack);
            turn(&p, disk[i], 0, SYNC_START, i+2, 1, 1, 1);
            turn(&p, disk[i], IO_ERROR | DROP, IO_FAILED, i+2, 1, 1, 1);
            if (p.ticks[disk[i]] == 1) turn(&p, disk[i], 0, BACKOFF, i+2, 1, 1, 1);
            stored[i] = replies[i] = 1;
        }
        turn(&p, WRITER, OOM | IO_ERROR, NO_MEMORY, 4, 1, 1, 1);
        unsigned delivered = 0, exposed = 0;
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = permutations[finish][2-i];
            bool lost = drops & (8u << j);
            stored[j] = j+2;
            if (!lost) {
                replies[j] = j+2;
                injected[j] = 4;
                ++delivered;
            }
            exposed += delivered >= 2;
            turn(&p, disk[j], lost ? DROP : 0, lost ? DROPPED : SYNCED,
                 4, votes(stored), votes(replies), votes(injected));
        }
        /* A final silent completion repairs the majority before reboot. */
        unsigned ack = votes(replies), bad = votes(injected);
        turn(&p, disk[1], 0, SYNC_START, 4, 3, ack, bad);
        turn(&p, disk[1], DROP, DROPPED, 4, 4, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, disk[0], 0, IDLE, 4, 4, 4, 4);
        CHECK(p.losses == exposed + (delivered >= 2));
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 36864 && cuts == 1207296 && losses == 46080);
    printf("reordered_epochs=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

/* Recover twice with writes still outstanding. The first crash shortens
   a two-record log. The second retains its replacement tail, but cancels
   two retries. In the third epoch the same disks race a later snapshot.
   Only the injected reporter can acknowledge four before two copies exist. */
static void successive_recoveries(void)
{
    unsigned cases = 0, cuts = 0, losses = 0;
    for (unsigned start = 0; start < 6; ++start)
    for (unsigned order = 0; order < 6; ++order)
    for (unsigned clocks = 0; clocks < 8; ++clocks)
    for (unsigned drops = 0; drops < 256; ++drops) {
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        const unsigned *finish = permutations[order];
        unsigned disk[3], stored[3] = {1,1,1}, replies[3] = {1,1,1};
        for (unsigned i = 0; i < 3; ++i) {
            disk[i] = SYNC_A + permutations[start][i];
            p.ticks[disk[i]] = 1 + ((clocks >> i) & 1);
        }
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        turn(&p, disk[0], 0, SYNC_START, 1, 0, 0, 0);
        turn(&p, WRITER, 0, APPEND, 2, 0, 0, 0);
        turn(&p, disk[1], 0, SYNC_START, 2, 0, 0, 0);
        turn(&p, disk[2], 0, SYNC_START, 2, 0, 0, 0);
        turn(&p, disk[2], IO_ERROR | DROP, IO_FAILED, 2, 0, 0, 0);
        unsigned ack = !(drops & 3);
        turn(&p, disk[0], drops & 1 ? DROP : 0, drops & 1 ? DROPPED : SYNCED, 2, 0, 0, 0);
        turn(&p, disk[1], drops & 2 ? DROP : 0, drops & 2 ? DROPPED : SYNCED, 2, 1, ack, ack);
        turn(&p, REBOOT, 0, RECOVER, 1, 1, ack, ack);
        turn(&p, disk[2], 0, IDLE, 1, 1, 1, 1);

        p.replaced = true;
        turn(&p, WRITER, 0, APPEND, 2, 1, 1, 1);
        for (unsigned i = 0; i < 3; ++i)
            turn(&p, disk[i], 0, SYNC_START, 2, 1, 1, 1);
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = finish[i], id = disk[j];
            bool lost = drops & (4u << j);
            ack = votes(replies);
            turn(&p, id, IO_ERROR | DROP, IO_FAILED, 2, votes(stored), ack, ack);
            if (p.ticks[id] == 1) turn(&p, id, DROP, BACKOFF, 2, votes(stored), ack, ack);
            stored[j] = 2;
            if (!lost) replies[j] = 2;
            ack = votes(replies);
            turn(&p, id, lost ? DROP : 0, lost ? DROPPED : SYNCED, 2, votes(stored), ack, ack);
        }
        /* A second drop applies only to a disk with an undelivered reply.
           Let the first finisher resend before racing the next append. */
        for (unsigned i = 0; i < 3; ++i)
            turn(&p, disk[i], DROP, replies[i] == 1 ? DROPPED : IDLE, 2, 2, ack, ack);
        unsigned first = finish[0];
        bool retry = replies[first] == 1;
        replies[first] = 2;
        ack = votes(replies);
        turn(&p, disk[first], 0, retry ? SYNCED : IDLE, 2, 2, ack, ack);
        turn(&p, WRITER, 0, APPEND, 3, 2, ack, ack);
        for (unsigned i = 0; i < 2; ++i) {
            turn(&p, disk[i], 0, SYNC_START, 3, 2, ack, ack);
            turn(&p, disk[i], IO_ERROR, IO_FAILED, 3, 2, ack, ack);
        }
        turn(&p, REBOOT, 0, RECOVER, 2, 2, ack, ack);
        turn(&p, disk[0], 0, IDLE, 2, 2, 2, 2);

        turn(&p, WRITER, 0, APPEND, 3, 2, 2, 2);
        for (unsigned i = 0; i < 2; ++i) {
            turn(&p, disk[i], 0, SYNC_START, 3, 2, 2, 2);
            turn(&p, disk[i], IO_ERROR, IO_FAILED, 3, 2, 2, 2);
        }
        turn(&p, WRITER, 0, APPEND, 4, 2, 2, 2);
        turn(&p, disk[2], 0, SYNC_START, 4, 2, 2, 2);
        turn(&p, WRITER, OOM | IO_ERROR, NO_MEMORY, 4, 2, 2, 2);
        unsigned delivered = 0, bad = 2;
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = finish[2-i];
            bool lost = drops & (32u << j);
            delivered += !lost;
            ack = delivered >= 2 ? 3 : 2;
            bad = delivered >= 2 ? 4 : 2;
            turn(&p, disk[j], lost ? DROP : 0, lost ? DROPPED : SYNCED, 4, i ? 3 : 2, ack, bad);
        }
        turn(&p, disk[0], 0, SYNC_START, 4, 3, ack, bad);
        turn(&p, disk[0], DROP, DROPPED, 4, 4, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, disk[1], 0, IDLE, 4, 4, 4, 4);
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    /* The injected quorum is visible after two deliveries in one quarter
       of schedules, and at the next two cuts in half of schedules. */
    CHECK(cases == 73728 && cuts == 3502080 && losses == cases/4 + cases);
    printf("successive_recoveries=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

static void fault_pair(Partition *p, unsigned id, unsigned end, unsigned durable,
                       unsigned ack, unsigned injected)
{
    for (unsigned i = 0; i < 2; ++i) {
        turn(p, id, i ? IO_ERROR : IO_ERROR | DROP, IO_FAILED, end, durable, ack, injected);
        if (p->ticks[id] == 1) turn(p, id, DROP, BACKOFF, end, durable, ack, injected);
    }
}

/* A silent repair closes the first loss interval. Abandon two writes
   while one disk has the whole tail and another is waiting to retry.
   Replace both records after reboot. Only disk 0 retries the new third
   record, so the injected fourth vote now needs a reply from disk 2.
   Deliver that reply even if its original completion was dropped. */
static void abandoned_pair(void)
{
    unsigned cases = 0, cuts = 0, losses = 0, reopened = 0;
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned early = 0; early < 6; ++early)
    for (unsigned late = 0; late < 6; ++late)
    for (unsigned clocks = 0; clocks < 8; ++clocks)
    for (unsigned drops = 0; drops < 64; ++drops) {
        Partition p = {.ticks = {[WRITER]=1, [REBOOT]=1}};
        unsigned disk[3];
        for (unsigned j = 0; j < 3; ++j) {
            disk[j] = SYNC_A + permutations[submit][j];
            p.ticks[disk[j]] = 1 + ((clocks >> j) & 1);
        }
        turn(&p, WRITER, 0, APPEND, 1, 0, 0, 0);
        for (unsigned j = 0; j < 2; ++j) {
            turn(&p, disk[j], 0, SYNC_START, 1, 0, 0, 0);
            fault_pair(&p, disk[j], 1, 0, 0, 0);
        }
        turn(&p, WRITER, DROP | OOM, DROPPED, 1, 0, 0, 0);
        turn(&p, WRITER, 0, APPEND, 2, 0, 0, 0);
        turn(&p, disk[2], 0, SYNC_START, 2, 0, 0, 0);
        unsigned delivered = 0;
        for (unsigned j = 0; j < 3; ++j) {
            unsigned i = permutations[early][j];
            bool drop = drops & (1u << i);
            delivered += !drop;
            turn(&p, disk[i], drop ? DROP : 0, drop ? DROPPED : SYNCED,
                 2, j != 0, delivered >= 2, delivered >= 2 ? 2 : 0);
        }
        unsigned ack = delivered >= 2, bad = 2*ack;
        turn(&p, disk[1], 0, SYNC_START, 2, 1, ack, bad);
        fault_pair(&p, disk[1], 2, 1, ack, bad);
        turn(&p, disk[1], DROP, DROPPED, 2, 2, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 2, 2, ack, bad);

        turn(&p, WRITER, 0, APPEND, 3, 2, ack, bad);
        turn(&p, disk[0], 0, SYNC_START, 3, 2, 2, 2);
        turn(&p, disk[1], 0, SYNC_START, 3, 2, 2, 2);
        turn(&p, disk[0], IO_ERROR, IO_FAILED, 3, 2, 2, 2);
        turn(&p, WRITER, 0, APPEND, 4, 2, 2, 2);
        turn(&p, disk[2], 0, SYNC_START, 4, 2, 2, 2);
        turn(&p, disk[2], DROP, DROPPED, 4, 2, 2, 2);
        turn(&p, REBOOT, 0, RECOVER, 2, 2, 2, 2);
        turn(&p, disk[0], 0, IDLE, 2, 2, 2, 2);

        p.new_tail = true;
        turn(&p, WRITER, 0, APPEND, 3, 2, 2, 2);
        turn(&p, disk[0], 0, SYNC_START, 3, 2, 2, 2);
        turn(&p, disk[1], 0, SYNC_START, 3, 2, 2, 2);
        fault_pair(&p, disk[0], 3, 2, 2, 2);
        turn(&p, WRITER, IO_ERROR | OOM, NO_MEMORY, 3, 2, 2, 2);
        turn(&p, WRITER, 0, APPEND, 4, 2, 2, 2);
        turn(&p, disk[2], 0, SYNC_START, 4, 2, 2, 2);
        unsigned replies[3] = {2,2,2}, injected[3] = {2,2,2};
        for (unsigned j = 0; j < 3; ++j) {
            unsigned i = permutations[late][j];
            bool drop = drops & (8u << i);
            if (!drop) {
                replies[i] = i == 2 ? 4 : 3;
                injected[i] = i == 1 ? 3 : 4;
            }
            turn(&p, disk[i], drop ? DROP : 0, drop ? DROPPED : SYNCED,
                 4, j ? 3 : 2, votes(replies), votes(injected));
        }
        bool resend = replies[2] == 2;
        reopened += resend && injected[0] == 4;
        replies[2] = injected[2] = 4;
        ack = votes(replies);
        bad = votes(injected);
        turn(&p, disk[2], 0, resend ? SYNCED : IDLE, 4, 3, ack, bad);
        turn(&p, disk[1], 0, SYNC_START, 4, 3, ack, bad);
        turn(&p, disk[1], IO_ERROR, IO_FAILED, 4, 3, ack, bad);
        if (p.ticks[disk[1]] == 1) turn(&p, disk[1], 0, BACKOFF, 4, 3, ack, bad);
        turn(&p, disk[1], DROP, DROPPED, 4, 4, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, disk[1], 0, IDLE, 4, 4, 4, 4);
        losses += p.losses;
        cuts += p.schedule.count;
        ++cases;
    }
    CHECK(cases == 110592 && reopened == cases/4);
    CHECK(cuts == 5363712);
    /* Mean loss cuts over all clocks and masks. The early quorum
       contributes 1/4 + 1/2, then four repair turns at 1/2.
       The late quorum needs disks 0 and 2 (1/12, then 1/4),
       followed by 3.5 turns at 1/2 after retransmission. */
    CHECK(losses == 29*cases/6);
    printf("abandoned_pairs=%u recovery_points=%u injected_losses=%u reopened=%u\n",
           cases, cuts, losses, reopened);
}

/* Three different snapshots survive the first round, independently of
   which reports arrived. Reboot twice before polling: truncation and
   repair do not, by themselves, advance the client's acknowledgment.
   Replace records 3 and 4. This time all snapshots stop at record 3,
   so only retried replies can claim 4 before the two silent repairs. */
static void split_reports(void)
{
    unsigned cases = 0, cuts = 0, losses = 0;
    for (unsigned last = 3; last <= 4; ++last)
    for (unsigned start = 0; start < 6; ++start)
    for (unsigned order = 0; order < 6; ++order)
    for (unsigned first = 0; first < 8; ++first)
    for (unsigned retry = 0; retry < 8; ++retry)
    for (unsigned second = 0; second < 8; ++second) {
        Partition p = {.ticks = {1, 1, 1, 1, 1}};
        unsigned disk[3], lengths[] = {1, 2, last};
        unsigned durable[3] = {0}, reported[3] = {0}, injected[3] = {2, 2, 2};
        for (unsigned j = 0; j < 3; ++j) disk[j] = SYNC_A + permutations[start][j];
        for (unsigned n = 1; n <= 4; ++n) {
            turn(&p, WRITER, 0, APPEND, n, 0, 0, 0);
            if (n <= 2 || n == last)
                turn(&p, disk[n <= 2 ? n-1 : 2], 0, SYNC_START, n, 0, 0, 0);
        }
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = permutations[order][i];
            bool drop = first & (1u << j);
            durable[j] = lengths[j];
            if (!drop) reported[j] = lengths[j];
            turn(&p, disk[j], drop ? DROP : 0, drop ? DROPPED : SYNCED,
                 4, votes(durable), votes(reported), votes(reported));
        }
        unsigned ack = votes(reported);
        turn(&p, REBOOT, 0, RECOVER, 2, 2, ack, ack);
        turn(&p, REBOOT, 0, RECOVER, 2, 2, ack, ack);
        turn(&p, disk[0], 0, IDLE, 2, 2, 2, 2);
        p.new_tail = true;
        turn(&p, WRITER, 0, APPEND, 3, 2, 2, 2);
        for (unsigned j = 0; j < 3; ++j) {
            reported[j] = 2;
            turn(&p, disk[j], 0, SYNC_START, 3, 2, 2, 2);
            if (retry & (1u << j)) {
                turn(&p, disk[j], IO_ERROR, IO_FAILED, 3, 2, 2, 2);
                turn(&p, disk[j], DROP, BACKOFF, 3, 2, 2, 2);
            }
        }
        turn(&p, WRITER, 0, APPEND, 4, 2, 2, 2);
        for (unsigned i = 0; i < 3; ++i) {
            unsigned j = permutations[order][2-i];
            bool drop = second & (1u << j);
            if (!drop) {
                reported[j] = 3;
                injected[j] = retry & (1u << j) ? 4 : 3;
            }
            turn(&p, disk[j], drop ? DROP : 0, drop ? DROPPED : SYNCED,
                 4, i ? 3 : 2, votes(reported), votes(injected));
        }
        ack = votes(reported);
        unsigned bad = votes(injected);
        for (unsigned j = 0; j < 2; ++j) {
            turn(&p, disk[j], 0, SYNC_START, 4, 3, ack, bad);
            turn(&p, disk[j], DROP, DROPPED, 4, 3+j, ack, bad);
        }
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, REBOOT, 0, RECOVER, 4, 4, ack, bad);
        turn(&p, disk[2], 0, IDLE, 4, 4, 4, 4);
        cuts += p.schedule.count;
        losses += p.losses;
        ++cases;
    }
    /* A retried and delivered reply has probability 1/4. There is one
       cut with two replies and four cuts with three before repair. */
    CHECK(cases == 36864 && cuts == 31*cases);
    CHECK(losses == cases/16 + 4*5*cases/32);
    printf("split_reports=%u recovery_points=%u injected_losses=%u\n", cases, cuts, losses);
}

/* Delay one or both stale intermediate lookups. A dependent root cannot
   publish while either branch is incomplete. The injected cache hit is
   visible at the link only after a separate write-back retry. */
static void cache_join(unsigned first, unsigned mask, unsigned delay)
{
    Schedule s = {0};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned turns = i % 2 ? 1 : 3;
        for (unsigned j = 0; j < turns; ++j) s.steps[s.count++] = (Choice){i, 1, 0, 0};
    }
    s.steps[s.count++] = (Choice){5, 1, 0, 0};
    for (unsigned i = 0; i < 2; ++i) {
        unsigned actor = i ? 10-first : first;
        if (mask & (1u << i))
            s.steps[s.count++] = (Choice){actor, 1, IO_ERROR, 0};
        s.steps[s.count++] = (Choice){7, 1, IO_ERROR, 0};
        s.steps[s.count++] = (Choice){actor, delay, DROP, 0};
        s.steps[s.count++] = (Choice){actor, 1, 0, 0};
        s.steps[s.count++] = (Choice){actor, 1, OOM, 0};
        s.steps[s.count++] = (Choice){actor, 1, 0, 0};
        s.steps[s.count++] = (Choice){actor, 1, 0, 0};
    }
    unsigned root = s.count;
    const unsigned faults[] = {0, OOM, 0, IO_ERROR, DROP, DROP, 0};
    for (unsigned i = 0; i < sizeof faults / sizeof *faults; ++i)
        s.steps[s.count++] = (Choice){7, 1, faults[i], 0};
    Trace t;
    CHECK(run(CACHE, false, &s, &t) == HOLDS && t.count == s.count);
    unsigned done = 0;
    for (unsigned i = 0; i < s.count; ++i) {
        check_certificate(s.steps[i].actor, done, t.events[i]);
        done = t.events[i].state[0];
    }
    CHECK(done == 255 && t.events[root].outcome == CACHE_HIT);
    CHECK(run(CACHE, true, &s, &t) == (mask ? STALE_PROOF : HOLDS));
    CHECK(t.count == s.count);
    if (mask) {
        const unsigned expected[] = {CACHE_MISS, NO_MEMORY, VERIFY,
                                      IO_FAILED, BACKOFF, DROPPED, PUBLISH};
        for (unsigned i = 0; i < t.count-root; ++i)
            CHECK(t.events[root+i].outcome == expected[i]);
    }
    Event last = t.events[t.count-1];
    unsigned stale = (mask & 1) + (mask >> 1);
    CHECK(last.state[0] == 255 && last.state[1] == 76 - stale);
}

static void cache_fan_in(void)
{
    unsigned cases = 0;
    for (unsigned mask = 0; mask < 4; ++mask)
        for (unsigned delay = 1; delay <= 4; ++delay)
            for (unsigned first = 4; first <= 6; first += 2) {
                cache_join(first, mask, delay);
                ++cases;
            }
    printf("cache_fan_in=%u\n", cases);
}

/* A stale source at 0 affects one intermediate, while source 2 feeds
   two. An initially fresh intermediate (5) must rebuild if source 2
   supplied its old certificate. Check the whole trace against costs
   derived from these paths rather than the simulator's packed keys. */
static void cache_paths(void)
{
    _Static_assert(STEPS >= 7*MODULES + 4 + 3, "cache trace capacity");
    const unsigned faults[] = {0, OOM, IO_ERROR | DROP, IO_ERROR | DROP, 0, DROP, 0};
    const enum Outcome miss[] = {CACHE_MISS, NO_MEMORY, VERIFY, IO_FAILED,
                                 BACKOFF, DROPPED, PUBLISH};
    unsigned cases = 0, stale = 0;
    for (unsigned a = 4; a <= 6; ++a)
    for (unsigned b = 4; b <= 6; ++b) if (a != b)
    for (unsigned first = 0; first <= 2; first += 2)
    for (unsigned mask = 0; mask < 4; ++mask)
    for (unsigned delay = 1; delay <= 4; ++delay)
    for (unsigned bug = 0; bug < 2; ++bug) {
        unsigned x = bug && (mask & 1), y = bug && (mask & 2);
        unsigned order[] = {1, first, 3, 2-first, a, b, 15-a-b, 7};
        unsigned cost[] = {3-x, 7, 11-y, 13, 15-x, 24-y, 28-y, 76-x-2*y};
        bool hit[] = {x, true, y, true, false, !y, false, !x && !y};
        unsigned done = 0, now = 0;
        Schedule s = {0};
        Event expected[STEPS];
        for (unsigned i = 0; i < MODULES; ++i) {
            unsigned id = order[i], deadline = 0, ticks = 1;
            if ((id == 0 || id == 2) && (mask & (1u << (id/2)))) {
                deadline = now+3;
                expected[s.count] = (Event){++now, IO_FAILED, {done, 0, 0, deadline}};
                s.steps[s.count++] = (Choice){id, 1, IO_ERROR | DROP, 0};
                ticks = delay;
                if (delay == 1) {
                    expected[s.count] = (Event){++now, BACKOFF, {done, 0, 0, deadline}};
                    s.steps[s.count++] = (Choice){id, 1, DROP, 0};
                }
            }
            if (id >= 4 && id < 7) {
                /* A premature root lookup cannot arm an I/O retry. */
                expected[s.count] = (Event){++now, IDLE, {done, 0, 0, 0}};
                s.steps[s.count++] = (Choice){7, 1, IO_ERROR, 0};
            }
            if (!hit[id]) deadline = 0;
            for (unsigned j = 0; j < 7; ++j) {
                enum Outcome outcome = hit[id] ? (j ? IDLE : CACHE_HIT) : miss[j];
                now += ticks;
                if (outcome == IO_FAILED) deadline = now+2;
                if (hit[id] || j == 6) done |= 1u << id;
                unsigned visible = hit[id] || j == 6 ? cost[id] : 0;
                unsigned pending = !hit[id] && j >= 2 ? cost[id] : 0;
                expected[s.count] = (Event){now, outcome, {done, visible, pending, deadline}};
                s.steps[s.count++] = (Choice){id, ticks, faults[j], 0};
                ticks = 1;
            }
        }
        Trace t;
        enum Finding want = x || y ? STALE_PROOF : HOLDS;
        CHECK(done == 255 && s.count <= STEPS);
        CHECK(run(CACHE, bug, &s, &t) == want && t.count == s.count);
        for (unsigned i = 0; i < t.count; ++i)
            CHECK(!memcmp(t.events+i, expected+i, sizeof(Event)));
        stale += want == STALE_PROOF;
        ++cases;
    }
    CHECK(cases == 384 && stale == 144);
    printf("cache_paths=%u stale_roots=%u\n", cases, stale);
}

/* Start each lookup one place early in every topological order. A
   sibling can enter backoff while its neighbour runs; a dependent
   cannot even start its retry clock before the premise is visible. */
typedef struct {
    Schedule s;
    Event expected[STEPS];
    unsigned done, retry[MODULES];
} CachePlan;

static void cache_step(CachePlan *p, unsigned id, unsigned faults, enum Outcome outcome,
                       unsigned visible, unsigned pending)
{
    unsigned i = p->s.count++;
    if (outcome == IO_FAILED) p->retry[id] = i+3;
    if (outcome == CACHE_MISS) p->retry[id] = 0;
    if (outcome == CACHE_HIT || outcome == PUBLISH) p->done |= 1u << id;
    p->s.steps[i] = (Choice){id, 1, faults, 0};
    p->expected[i] = (Event){i+1, outcome, {p->done, visible, pending, p->retry[id]}};
}

static bool start_lookup(CachePlan *p, unsigned id, unsigned mask)
{
    unsigned inputs = id < 4 ? 0 : id == 7 ? 0x70 : 3u << (id-4);
    bool ready = (p->done & inputs) == inputs;
    bool retry = mask & (1u << id);
    enum Outcome want = !ready ? IDLE : retry ? IO_FAILED : DROPPED;
    cache_step(p, id, retry ? IO_ERROR | DROP : DROP, want, 0, 0);
    return ready;
}

static unsigned cache_orders(unsigned *order, unsigned depth, unsigned used)
{
    if (depth < MODULES) {
        unsigned cases = 0;
        for (unsigned id = 0; id < MODULES; ++id) {
            if (used & (1u << id)) continue;
            if (id == 7 && depth != 7) continue;
            if (id >= 4 && id < 7 && (!(used & (1u << (id-4))) || !(used & (1u << (id-3)))))
                continue;
            order[depth] = id;
            cases += cache_orders(order, depth+1, used | (1u << id));
        }
        return cases;
    }
    _Static_assert(STEPS >= 7*MODULES, "lookup trace capacity");
    unsigned stale = 0, masked = 0;
    for (unsigned mask = 0; mask < 256; ++mask)
    for (unsigned bug = 0; bug < 2; ++bug) {
        /* Count lost units along each path. Retrying a fresh lookup
           at 5 or 7 can conceal a stale input under the injected bug. */
        unsigned old = bug ? mask : 0;
        bool x = old & 1, y = old & 4, a = old & 16, b = old & 32, c = old & 64;
        unsigned loss = (x || a) + (y && !b) + (y || c);
        bool hide = loss && (old & 128);
        bool hit[] = {x, true, y, true, a, !y || b, c, !loss || hide};
        unsigned cost[] = {3-x, 7, 11-y, 13, 15-(x || a), 24-(y && !b),
                           28-(y || c), hide ? 76 : 76-loss};
        CachePlan p = {0};
        bool started = false;
        for (unsigned i = 0; i < MODULES; ++i) {
            unsigned id = order[i];
            if (!started) start_lookup(&p, id, mask);
            started = i+1 < MODULES && start_lookup(&p, order[i+1], mask);
            if (p.s.count+1 < p.retry[id]) cache_step(&p, id, DROP, BACKOFF, 0, 0);
            if (hit[id]) {
                cache_step(&p, id, 0, CACHE_HIT, cost[id], 0);
            } else {
                cache_step(&p, id, 0, CACHE_MISS, 0, 0);
                cache_step(&p, id, OOM, NO_MEMORY, 0, 0);
                cache_step(&p, id, IO_ERROR | DROP, VERIFY, 0, cost[id]);
                cache_step(&p, id, 0, PUBLISH, cost[id], cost[id]);
            }
        }
        Trace t;
        enum Finding want = loss && !hide ? STALE_PROOF : HOLDS;
        CHECK(run(CACHE, bug, &p.s, &t) == want && t.count == p.s.count);
        for (unsigned i = 0; i < t.count; ++i)
            CHECK(!memcmp(t.events+i, p.expected+i, sizeof(Event)));
        stale += want == STALE_PROOF;
        masked += hide;
    }
    CHECK(stale == 120 && masked == 120);
    return 1;
}

static void cache_lookahead(void)
{
    unsigned order[MODULES];
    unsigned orders = cache_orders(order, 0, 0);
    CHECK(orders == 272);
    printf("cache_orders=%u lookup_traces=%u\n", orders, orders*256*2);
}

/* Two independent slots have verified work in flight. Delay both writes
   and publish in either order. When the injected lookup bug accepts an
   old certificate early, every later turn of that slot is idle. */
static void staged(CachePlan *p, unsigned id, unsigned cost, unsigned faults,
                   enum Outcome want, unsigned pending)
{
    if (p->done & (1u << id)) cache_step(p, id, faults, IDLE, cost-1, 0);
    else cache_step(p, id, faults, want, want == PUBLISH ? cost : 0, pending);
}

static void publish_pair(CachePlan *p, unsigned base, unsigned order, unsigned mask, bool bug)
{
    const unsigned work[] = {3, 11, 15, 28};
    unsigned slots[] = {base, base+2};
    for (unsigned i = 0; i < 2; ++i) {
        unsigned id = slots[i ^ (order & 1)], cost = work[id/2];
        bool retry = base == 4 && i == 0;
        if (retry) {
            cache_step(p, id, IO_ERROR | DROP, IO_FAILED, 0, 0);
            cache_step(p, id, IO_ERROR, BACKOFF, 0, 0);
        } else cache_step(p, id, DROP, DROPPED, 0, 0);
        if (retry && bug) cache_step(p, id, 0, CACHE_HIT, cost-1, 0);
        else cache_step(p, id, 0, CACHE_MISS, 0, 0);
        if (mask & (1u << (id/2)))
            staged(p, id, cost, OOM | DROP, NO_MEMORY, 0);
        staged(p, id, cost, IO_ERROR | DROP, VERIFY, cost);
    }
    /* A blocked downstream lookup must not start its own retry clock.
       Module 5 stays unscheduled, so the root cannot proceed even when
       one of its other dependencies was incorrectly reported as done. */
    for (unsigned i = 0; i < 2; ++i) {
        unsigned id = slots[i], cost = work[id/2];
        staged(p, id, cost, IO_ERROR | DROP | OOM, IO_FAILED, cost);
        if (mask & (16u << (id/2))) staged(p, id, cost, DROP, BACKOFF, cost);
        else cache_step(p, base ? 7 : id+4, IO_ERROR, IDLE, 0, 0);
    }
    for (unsigned i = 0; i < 2; ++i) {
        unsigned id = slots[i ^ ((order >> 1) & 1)], cost = work[id/2];
        if (mask & (256u << (id/2))) staged(p, id, cost, DROP | OOM, DROPPED, cost);
        staged(p, id, cost, OOM, PUBLISH, cost);
    }
}

/* The normal root costs 9+15+24+28. Exactly one intermediate lookup
   retries, so a faulty run loses one unit. Retrying the root can mask
   that loss. Compare both runs of exactly the same choices, including
   each pending value and deadline before publication. */
static void publication_barriers(void)
{
    _Static_assert(STEPS >= 2+4*8+1+8, "publication schedule capacity");
    unsigned cases = 0, stale = 0, masked = 0, events = 0;
    for (unsigned order = 0; order < 16; ++order)
    for (unsigned mask = 0; mask < 4096; ++mask)
    for (unsigned retry = 0; retry < 2; ++retry) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            cache_step(p, 1, 0, CACHE_HIT, 7, 0);
            cache_step(p, 3, 0, CACHE_HIT, 13, 0);
            publish_pair(p, 0, order, mask, bug);
            publish_pair(p, 4, order >> 2, mask, bug);
            cache_step(p, 7, IO_ERROR | DROP, IDLE, 0, 0);
            cache_step(p, 5, 0, CACHE_HIT, 24, 0);
            if (retry) {
                cache_step(p, 7, IO_ERROR, IO_FAILED, 0, 0);
                cache_step(p, 7, 0, BACKOFF, 0, 0);
            }
            bool lost = bug && !retry;
            cache_step(p, 7, 0, lost ? CACHE_MISS : CACHE_HIT, lost ? 0 : 76, 0);
            cache_step(p, 7, OOM, lost ? NO_MEMORY : IDLE, lost ? 0 : 76, 0);
            cache_step(p, 7, 0, lost ? VERIFY : IDLE, lost ? 0 : 76, lost ? 75 : 0);
            cache_step(p, 7, 0, lost ? PUBLISH : IDLE, lost ? 75 : 76, lost ? 75 : 0);
            Trace t;
            enum Finding want = lost ? STALE_PROOF : HOLDS;
            CHECK(run(CACHE, bug, &p->s, &t) == want && t.count == p->s.count);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            events += t.count;
            stale += lost;
            masked += bug && retry;
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    CHECK(cases == 131072 && stale == 65536 && masked == stale);
    CHECK(events == 2*cases*38);
    printf("publication_schedules=%u events=%u stale=%u masked=%u\n", cases, events, stale, masked);
}

/* A hit completes a slot on lookup. Replaying a fixed schedule must
   therefore make all its later build and publication turns idle. */
static void after_lookup(CachePlan *p, unsigned id, bool hit, unsigned cost,
                         unsigned faults, enum Outcome want)
{
    if (hit) cache_step(p, id, faults, IDLE, cost, 0);
    else cache_step(p, id, faults, want, want == PUBLISH ? cost : 0,
                    want == NO_MEMORY ? 0 : cost);
}

/* Retry a stale leaf feeding two parents. An injected hit at module 2
   loses one unit at both 5 and 6. A retry at 5 can hide its own loss;
   an unrelated stale hit at 4 can introduce another. Vary verification
   and publication orders independently across the three parent slots. */
static void retry_fanout(void)
{
    _Static_assert(STEPS >= 12+3*11+6, "fanout trace capacity");
    unsigned cases = 0, stale = 0, events = 0, missing[4] = {0};
    for (unsigned build = 0; build < 6; ++build)
    for (unsigned write = 0; write < 6; ++write)
    for (unsigned mask = 0; mask < 2048; ++mask) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            cache_step(p, 0, 0, CACHE_MISS, 0, 0);
            cache_step(p, 1, 0, CACHE_HIT, 7, 0);
            cache_step(p, 0, DROP, VERIFY, 0, 3);
            cache_step(p, 0, 0, PUBLISH, 3, 3);
            cache_step(p, 3, 0, CACHE_HIT, 13, 0);
            cache_step(p, 2, IO_ERROR | DROP, IO_FAILED, 0, 0);
            cache_step(p, 2, OOM, BACKOFF, 0, 0);
            cache_step(p, 2, 0, bug ? CACHE_HIT : CACHE_MISS, bug ? 10 : 0, 0);
            after_lookup(p, 2, bug, 11-bug, OOM, NO_MEMORY);
            after_lookup(p, 2, bug, 11-bug, 0, VERIFY);
            after_lookup(p, 2, bug, 11-bug, 0, PUBLISH);
            cache_step(p, 7, IO_ERROR, IDLE, 0, 0);

            bool hit[] = {bug && (mask & 1), !bug || (mask & 2), bug && (mask & 4)};
            unsigned cost[] = {15-hit[0], 23+hit[1], 28-bug};
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[build][i], id = 4+j;
                if (mask & (1u << j)) {
                    cache_step(p, id, IO_ERROR, IO_FAILED, 0, 0);
                    cache_step(p, id, DROP, BACKOFF, 0, 0);
                } else cache_step(p, id, DROP, DROPPED, 0, 0);
                cache_step(p, id, 0, hit[j] ? CACHE_HIT : CACHE_MISS, hit[j] ? cost[j] : 0, 0);
                if (mask & (8u << j)) after_lookup(p, id, hit[j], cost[j], OOM, NO_MEMORY);
                after_lookup(p, id, hit[j], cost[j], IO_ERROR | DROP, VERIFY);
            }
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[build][2-i];
                after_lookup(p, 4+j, hit[j], cost[j], IO_ERROR | OOM, IO_FAILED);
                after_lookup(p, 4+j, hit[j], cost[j], DROP, BACKOFF);
            }
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[write][i];
                if (mask & 512) {
                    after_lookup(p, 4+j, hit[j], cost[j], IO_ERROR, IO_FAILED);
                    after_lookup(p, 4+j, hit[j], cost[j], OOM, BACKOFF);
                }
                if (mask & (64u << j)) after_lookup(p, 4+j, hit[j], cost[j], DROP, DROPPED);
                after_lookup(p, 4+j, hit[j], cost[j], 0, PUBLISH);
            }
            if (mask & 1024) {
                cache_step(p, 7, IO_ERROR, IO_FAILED, 0, 0);
                cache_step(p, 7, 0, BACKOFF, 0, 0);
            }
            bool fresh = !bug || (mask & 1024);
            unsigned root = fresh ? 76 : 9+cost[0]+cost[1]+cost[2];
            cache_step(p, 7, 0, fresh ? CACHE_HIT : CACHE_MISS, fresh ? root : 0, 0);
            after_lookup(p, 7, fresh, root, OOM, NO_MEMORY);
            after_lookup(p, 7, fresh, root, 0, VERIFY);
            after_lookup(p, 7, fresh, root, 0, PUBLISH);
            Trace t;
            CHECK(run(CACHE, bug, &p->s, &t) == (fresh ? HOLDS : STALE_PROOF));
            CHECK(t.count == p->s.count && p->done == 255);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            events += t.count;
            stale += !fresh;
            ++missing[76-root];
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    CHECK(cases == 73728 && events == 6266880 && stale == cases/2);
    CHECK(missing[1] == stale/4 && missing[2] == stale/2 && missing[3] == stale/4);
    printf("retry_fanout=%u events=%u stale=%u masked=%u\n", cases, events, stale, cases-stale);
}

/* Replay the same choices whether a lookup hits or not. A fresh hit
   and a retried stale hit both make subsequent work on that slot idle. */
static void lookup_publish(CachePlan *p, unsigned id, bool retry, bool hit,
                           unsigned cost, bool pressure, bool drop)
{
    if (retry) {
        cache_step(p, id, IO_ERROR | DROP, IO_FAILED, 0, 0);
        cache_step(p, id, DROP, BACKOFF, 0, 0);
    } else cache_step(p, id, DROP, DROPPED, 0, 0);
    cache_step(p, id, 0, hit ? CACHE_HIT : CACHE_MISS, hit ? cost : 0, 0);
    if (pressure) after_lookup(p, id, hit, cost, OOM, NO_MEMORY);
    after_lookup(p, id, hit, cost, 0, VERIFY);
    if (drop) after_lookup(p, id, hit, cost, DROP, DROPPED);
    after_lookup(p, id, hit, cost, 0, PUBLISH);
}

/* Sources 0 and 2 can independently lose one unit on a retried hit.
   At 4 and 6, changing the first prerequisite gives the same total as
   the cached entry's outdated SECOND prerequisite. The key still differs:
   require a miss and the full build sequence, not just a matching cost. */
static void independent_sources(void)
{
    _Static_assert(STEPS >= 4+2+2*6+3+3*7+5, "two-source schedule capacity");
    unsigned cases = 0, events = 0, missing[4] = {0};
    for (unsigned start = 0; start < 4; ++start)
    for (unsigned order = 0; order < 6; ++order)
    for (unsigned reads = 0; reads < 64; ++reads)
    for (unsigned writes = 0; writes < 32; ++writes)
    for (unsigned pressure = 0; pressure < 8; ++pressure) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            bool a = bug && (reads & 1), b = bug && (reads & 2);
            for (unsigned i = 0; i < 4; ++i) {
                unsigned id = (start+i) % 4;
                cache_step(p, id < 2 ? 4 : 6, IO_ERROR, IDLE, 0, 0);
                if (id & 1) cache_step(p, id, 0, CACHE_HIT, id == 1 ? 7 : 13, 0);
                else {
                    unsigned bit = 1u << (id/2);
                    bool hit = id ? b : a;
                    lookup_publish(p, id, reads & bit, hit, (id ? 11u : 3u)-hit,
                                   false, writes & bit);
                }
            }
            bool hit[] = {bug && (reads & 4), !b || (reads & 8), bug && (reads & 16)};
            unsigned costs[] = {15-(a || hit[0]), 23+hit[1], 28-(b || hit[2])};
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[order][i], bit = 4u << j;
                cache_step(p, 7, IO_ERROR, IDLE, 0, 0);
                lookup_publish(p, j+4, reads & bit, hit[j], costs[j],
                               pressure & (1u << j), writes & bit);
            }
            unsigned rebuilt = 9+costs[0]+costs[1]+costs[2];
            bool cached = rebuilt == 76 || (bug && (reads & 32));
            unsigned root = cached ? 76 : rebuilt;
            lookup_publish(p, 7, reads & 32, cached, root, false, false);
            Trace t;
            CHECK(run(CACHE, bug, &p->s, &t) == (root == 76 ? HOLDS : STALE_PROOF));
            CHECK(t.count == p->s.count && p->done == 255);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            if (bug) ++missing[76-root];
            events += t.count;
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    /* Of the 64 read masks, 32 reuse the final link and two more
       leave every parent fresh. The others lose one to three units. */
    CHECK(cases == 393216 && events == 80*cases);
    CHECK(missing[0] == 34*cases/64 && missing[1] == 10*cases/64);
    CHECK(missing[2] == 14*cases/64 && missing[3] == 6*cases/64);
    printf("source_pairs=%u events=%u stale_links=%u\n", cases, events, cases-missing[0]);
}

/* Two epochs fill the entire schedule. Three snapshots cover distinct
   lengths, so vote on their ranks instead of modelling the disk queues.
   The first crash can retain none, one, or the middle prefix. The final
   crash is exactly at STEPS and must still test the acknowledged prefix. */
typedef struct {
    Schedule s;
    Event expected[STEPS];
    unsigned now, end, durable, ack, tail[STEPS+1];
} Journal;

static void record(Journal *j, unsigned actor, unsigned ticks, unsigned faults,
                   unsigned value, enum Outcome result)
{
    unsigned i = j->s.count++;
    CHECK(i < STEPS);
    j->s.steps[i] = (Choice){actor, ticks, faults, value};
    j->now += ticks;
    j->expected[i] = (Event){j->now, result,
        {j->end, j->durable, j->ack, j->tail[j->end]}};
}

static void replay_epoch(Journal *j, const unsigned *disk, const unsigned *order,
                         unsigned mid, unsigned faults, unsigned retry, bool last,
                         bool inject)
{
    unsigned base = j->end, offset[] = {0, 1, mid, last ? 22u : 19u};
    unsigned saved[3] = {0}, heard[3] = {0};
    unsigned next = 1;
    for (unsigned i = 1; i <= offset[3]; ++i) {
        unsigned value = (last ? 0x80000000u : 0u) | i;
        j->tail[++j->end] = value;
        record(j, WRITER, 1, 0, value, APPEND);
        if (i != offset[next]) continue;
        unsigned id = next++ - 1;
        record(j, SYNC_A + disk[id], 1, 0, 0, SYNC_START);
        if (retry & (1u << id))
            record(j, SYNC_A + disk[id], 1, IO_ERROR | DROP, 0, IO_FAILED);
        else
            record(j, WRITER, 1, DROP | OOM, UINT32_MAX, DROPPED);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned id = order[i];
        unsigned mode = faults % 3;
        faults /= 3;
        if (mode != 2) saved[id] = id+1;
        if (!mode) heard[id] = inject && (retry & (1u << id)) ? 3 : id+1;
        j->durable = base + offset[votes(saved)];
        j->ack = base + offset[votes(heard)];
        record(j, SYNC_A + disk[id], 2, mode == 2 ? IO_ERROR : mode ? DROP : 0,
               0, mode == 2 ? IO_FAILED : mode ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    if (!last) {
        /* Recovery repairs even a disk still waiting on a failed sync. */
        j->ack = j->durable;
        for (unsigned i = 0; i < 3; ++i)
            record(j, SYNC_A + disk[i], 1, IO_ERROR, 0, IDLE);
    }
}

static void last_turn_recovery(void)
{
    _Static_assert(STEPS == 64, "two full replay epochs");
    unsigned cases = 0, losses = 0, events = 0;
    const unsigned mid[] = {2, 10, 18};
    for (unsigned m = 0; m < 3; ++m)
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned first = 0; first < 27; ++first)
    for (unsigned retry = 0; retry < 8; ++retry)
    for (unsigned drops = 0; drops < 8; ++drops) {
        unsigned second = (drops & 1) + 3*((drops >> 1) & 1) + 9*(drops >> 2);
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            replay_epoch(j, permutations[submit], permutations[finish], mid[m],
                         first, 0, false, bug);
            replay_epoch(j, permutations[finish], permutations[submit], mid[2-m],
                         second, retry, true, bug);
            enum Finding want = j->ack > j->durable ? LOST_PREFIX : HOLDS;
            CHECK(bug || want == HOLDS);
            Trace t;
            CHECK(j->s.count == STEPS && run(WAL, bug, &j->s, &t) == want);
            CHECK(t.count == STEPS);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(&t.events[i], &j->expected[i], sizeof(Event)));
            events += t.count;
            losses += want == LOST_PREFIX;
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    CHECK(cases == 186624 && losses == cases/4 && events == 128*cases);
    printf("last_turn_recoveries=%u events=%u injected_losses=%u\n", cases, events, losses);
}

/* Overlap the two stale source reads. A parent probes the cache before
   either new certificate is published. That read can start a retry only
   when the injected stale hit made its inputs visible too soon. The same
   race at the linker can then mask all three incorrect parent keys. */
static void early_cache_reads(void)
{
    _Static_assert(STEPS >= 2+4+3+6+1+4+3+1+6+4, "early cache read schedule");
    unsigned cases = 0, events = 0, masked = 0, deficit[4] = {0};
    for (unsigned first = 0; first < 2; ++first)
    for (unsigned write = 0; write < 2; ++write)
    for (unsigned probe = 0; probe < 6; ++probe)
    for (unsigned publish = 0; publish < 6; ++publish)
    for (unsigned reads = 0; reads < 4; ++reads)
    for (unsigned errors = 0; errors < 8; ++errors)
    for (unsigned drops = 0; drops < 4; ++drops) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            bool source[] = {bug && (reads & 1), bug && (reads & 2)};
            unsigned cost[] = {3-source[0], 11-source[1]};
            cache_step(p, 1, 0, CACHE_HIT, 7, 0);
            cache_step(p, 3, 0, CACHE_HIT, 13, 0);
            for (unsigned i = 0; i < 2; ++i) {
                unsigned j = first ^ i;
                bool retry = reads & (1u << j);
                cache_step(p, 2*j, retry ? IO_ERROR : DROP, retry ? IO_FAILED : DROPPED, 0, 0);
            }
            /* The other read consumes exactly the backoff interval. */
            for (unsigned i = 0; i < 2; ++i) {
                unsigned j = first ^ i;
                cache_step(p, 2*j, 0, source[j] ? CACHE_HIT : CACHE_MISS,
                           source[j] ? cost[j] : 0, 0);
            }
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[probe][i];
                CHECK(start_lookup(p, 4+j, errors << 4) == source[j != 0]);
            }
            for (unsigned i = 0; i < 2; ++i) {
                unsigned j = first ^ i;
                after_lookup(p, 2*j, source[j], cost[j], OOM, NO_MEMORY);
                after_lookup(p, 2*j, source[j], cost[j], 0, VERIFY);
                after_lookup(p, 2*j, source[j], cost[j], IO_ERROR, IO_FAILED);
            }
            cache_step(p, 7, IO_ERROR, IDLE, 0, 0);
            for (unsigned i = 0; i < 2; ++i) {
                unsigned j = write ^ i;
                if (drops & (1u << j)) after_lookup(p, 2*j, source[j], cost[j], DROP, DROPPED);
                after_lookup(p, 2*j, source[j], cost[j], 0, PUBLISH);
            }
            bool hit[] = {source[0] && (errors & 1), !source[1] || (errors & 2),
                          source[1] && (errors & 4)};
            unsigned work[] = {15-source[0], 23+hit[1], 28-source[1]};
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[probe][2-i];
                cache_step(p, 4+j, 0, hit[j] ? CACHE_HIT : CACHE_MISS, hit[j] ? work[j] : 0, 0);
            }
            bool early = hit[0] && hit[1] && hit[2];
            CHECK(start_lookup(p, 7, 128) == early);
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[publish][i];
                after_lookup(p, 4+j, hit[j], work[j], 0, VERIFY);
                after_lookup(p, 4+j, hit[j], work[j], 0, PUBLISH);
            }
            unsigned fresh = 9 + work[0] + work[1] + work[2];
            bool reused = early || fresh == 76;
            unsigned root = reused ? 76 : fresh;
            lookup_publish(p, 7, false, reused, root, false, false);
            Trace t;
            CHECK(run(CACHE, bug, &p->s, &t) == (root == 76 ? HOLDS : STALE_PROOF));
            CHECK(t.count == p->s.count && p->done == 255);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            CHECK(root >= 73 && root <= 76 && (bug || root == 76));
            if (bug) ++deficit[76-root];
            masked += early;
            events += t.count;
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    /* Across the 32 read/error combinations, eight never see a stale
       source. Only both stale reads and all three early errors mask it. */
    CHECK(cases == 18432 && masked == cases/32);
    CHECK(deficit[0] == 9*cases/32 && deficit[1] == 12*cases/32);
    CHECK(deficit[2] == 7*cases/32 && deficit[3] == 4*cases/32);
    printf("early_reads=%u events=%u stale_roots=%u masked=%u\n",
           cases, events, cases-deficit[0], masked);
}

/* Four crashes, each after a partial fan-out of the same four offsets.
   Change the payload on every reuse. A post-repair poll must see no
   pending retry, even for a disk that failed immediately before reboot. */
static void overwrite_epoch(Journal *j, unsigned epoch, const unsigned *disk,
                            const unsigned *order, unsigned mode, unsigned retry, bool bug)
{
    const unsigned failures[] = {OOM, IO_ERROR, DROP | OOM | IO_ERROR};
    const enum Outcome refused[] = {NO_MEMORY, IO_FAILED, DROPPED};
    unsigned base = j->end, saved[3] = {0}, heard[3] = {0};
    unsigned actor[3];
    for (unsigned i = 0; i < 3; ++i) actor[i] = SYNC_A + disk[(i+epoch)%3];
    j->ack = base;
    record(j, actor[0], 1, IO_ERROR, 0, IDLE);
    for (unsigned i = 0; i < 4; ++i) {
        unsigned value = (epoch << 30) | (base << 8) | (i+1);
        j->tail[++j->end] = value;
        record(j, WRITER, 1, 0, value, APPEND);
        if (i == 3) break;
        record(j, actor[i], 1, 0, 0, SYNC_START);
        if (retry & (1u << i)) record(j, actor[i], 1, IO_ERROR | DROP, 0, IO_FAILED);
        else record(j, WRITER, 1, failures[i], ~value, refused[i]);
        if (i == 2) {
            if (retry & 4) record(j, actor[i], 1, DROP, 0, BACKOFF);
            else record(j, WRITER, 1, OOM | IO_ERROR, ~value, NO_MEMORY);
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = order[(i+epoch)%3], fault = mode%3;
        mode /= 3;
        if (fault != 2) saved[k] = k+1;
        if (!fault) heard[k] = bug && (retry & (1u << k)) ? 4 : k+1;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, actor[k], i+1, fault == 2 ? IO_ERROR : fault ? DROP : 0, 0,
               fault == 2 ? IO_FAILED : fault ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
}

static void crash_windows(void)
{
    _Static_assert(STEPS == 4*16, "four crash windows");
    unsigned cases = 0, events = 0, stops[5] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned a = 0; a < 27; ++a)
    for (unsigned b = 0; b < 27; ++b)
    for (unsigned mask = 0; mask < 8; ++mask) {
        /* Reflect each completion from success to failure or vice versa
           two crashes later. A dropped notification stays dropped. */
        unsigned modes[] = {a, b, 26-a, 26-b};
        unsigned swap = ((mask << 1) | (mask >> 2)) & 7;
        unsigned retries[] = {mask, swap, mask^7, swap^7};
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned e = 0; e < 4; ++e) {
                overwrite_epoch(j, e, permutations[submit], permutations[finish],
                                modes[e], retries[e], bug);
                if (j->ack > j->durable) { stop = e+1; break; }
            }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            /* Run the full input in both modes. Loss stops the event
               stream at the first offending recovery, not one turn later. */
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == (stop ? 16*stop : STEPS) && t.count == j->s.count);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, j->expected+i, sizeof(Event)));
            events += t.count;
        }
        ++cases;
    }
    /* Count first loss by comparing the second longest reported and
       saved suffixes. The disk names do not affect the outcome. */
    CHECK(cases == 209952 && events == 24444288 && stops[0] == 115200);
    CHECK(stops[1] == 27216 && stops[2] == 22824 && stops[3] == 24552 && stops[4] == 20160);
    printf("crash_windows=%u events=%u surviving=%u losses=%u,%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3], stops[4]);
}

/* Keep the third submission outstanding while the other two disks
   complete and submit again. A renewed snapshot covers three or four
   writes, but a retried notification in the mutant reports all five.
   Recovery repairs even disks whose first report never arrived. */
static void renewed_epoch(Journal *j, unsigned epoch, const unsigned *disk,
                          const unsigned *order, unsigned reverse, unsigned drop,
                          unsigned early, unsigned retry, unsigned modes, bool bug)
{
    unsigned base = j->end, actor[3], saved[3] = {0}, heard[3] = {0};
    unsigned renewed[] = {early == 0 ? 3 : 4, early == 1 ? 3 : 4, 3};
    unsigned mode[3];
    for (unsigned i = 0; i < 3; ++i) {
        actor[i] = SYNC_A + disk[(i+epoch)%3];
        mode[i] = (modes%3 + epoch)%3;
        modes /= 3;
    }
    for (unsigned n = 1; n <= 5; ++n) {
        unsigned value = ((epoch+1) << 28) | n;
        j->tail[++j->end] = value;
        record(j, WRITER, 1, 0, value, APPEND);
        if (n <= 2) {
            /* The first disk turn, not the append, observes repaired votes. */
            j->ack = base;
            record(j, actor[n-1], 1, 0, 0, SYNC_START);
        }
        for (unsigned i = 0; i < 3; ++i) {
            unsigned k = 2-i;
            if (renewed[k] != n) continue;
            record(j, actor[k], 1, 0, 0, SYNC_START);
            if (retry & (1u << k)) record(j, actor[k], 1, IO_ERROR, 0, IO_FAILED);
            else record(j, WRITER, 1, OOM, ~value, NO_MEMORY);
            if (k != 2) continue;
            for (unsigned q = 0; q < 2; ++q) {
                unsigned d = q ^ reverse;
                bool silent = drop & (1u << d);
                saved[d] = d+1;
                if (!silent) heard[d] = d+1;
                j->durable = base + votes(saved);
                j->ack = base + votes(heard);
                record(j, actor[d], 1, silent ? DROP : 0, 0, silent ? DROPPED : SYNCED);
            }
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = order[i];
        if (mode[k] != 2) saved[k] = renewed[k];
        if (!mode[k]) heard[k] = bug && (retry & (1u << k)) ? 5 : renewed[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, actor[k], 1+i, mode[k] == 2 ? IO_ERROR : mode[k] ? DROP : 0, 0,
               mode[k] == 2 ? IO_FAILED : mode[k] ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
}

static void renewed_quorums(void)
{
    unsigned cases = 0, events = 0, stops[4] = {0};
    for (unsigned disk = 0; disk < 6; ++disk)
    for (unsigned order = 0; order < 6; ++order)
    for (unsigned reverse = 0; reverse < 2; ++reverse)
    for (unsigned drop = 0; drop < 4; ++drop)
    for (unsigned early = 0; early < 3; ++early)
    for (unsigned retry = 0; retry < 8; ++retry)
    for (unsigned modes = 0; modes < 27; ++modes) {
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned e = 0; e < 3; ++e) {
                unsigned mask = ((retry >> e) | (retry << (3-e))) & 7;
                renewed_epoch(j, e, permutations[disk], permutations[order], reverse,
                              drop ^ e, (early+e)%3, mask, modes, bug);
                if (j->ack > j->durable) { stop = e+1; break; }
            }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == 19*(stop ? stop : 3) && t.count == j->s.count);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, j->expected+i, sizeof(Event)));
            events += t.count;
        }
        ++cases;
    }
    /* Two successful replies are necessary for loss. Each disk replies
       in just one epoch, so the three loss windows are disjoint. */
    CHECK(cases == 186624 && stops[0] == 2*cases/3);
    for (unsigned i = 1; i <= 3; ++i) CHECK(stops[i] == cases/9);
    CHECK(events == 114*cases - 57*(cases/9));
    printf("renewed_quorums=%u events=%u injected_losses=%u\n", cases, events, cases-stops[0]);
}

/* Reuse a dirty output buffer. A partial replay must agree up to the cut,
   including an early finding, without carrying that result into the next run. */
static void split_replay(enum Workload w, bool bug, const Schedule *s, unsigned cut,
                         const Trace *full, enum Finding finding)
{
    Schedule prefix = *s;
    Trace t;
    CHECK(cut <= s->count);
    prefix.count = cut;
    unsigned n = cut < full->count ? cut : full->count;
    memset(&t, 0xff, sizeof t);
    CHECK(run(w, bug, &prefix, &t) == (cut < full->count ? HOLDS : finding));
    CHECK(t.count == n && !memcmp(t.events, full->events, n * sizeof(Event)));
    CHECK(run(w, bug, s, &t) == finding);
    CHECK(t.count == full->count && !memcmp(t.events, full->events, t.count * sizeof(Event)));
}

/* Six successive recoveries reuse the uncommitted suffix. The first
   replica always starts before the second write, the last starts after
   it, and the middle replica can belong to either quorum. A retry can
   therefore lose data only when a report outruns the durable majority. */
static void handoff(Journal *j, unsigned epoch, const unsigned *submit, const unsigned *finish,
                    bool late, bool retry, unsigned reports, bool bug)
{
    unsigned base = j->end, actor[3], saved[3] = {0}, heard[3] = {0};
    unsigned cutoff[] = {1, late ? 2u : 1u, 2};
    for (unsigned k = 0; k < 3; ++k) actor[k] = SYNC_A + submit[(k+epoch)%3];
    for (unsigned n = 1; n <= 2; ++n) {
        unsigned value = ((epoch+1) << 24) | (base << 8) | n;
        j->tail[++j->end] = value;
        record(j, WRITER, 1, 0, value, APPEND);
        /* Only the first sync observes the repaired reports. */
        j->ack = base;
        for (unsigned k = 0; k < 3; ++k) {
            if (cutoff[k] != n) continue;
            record(j, actor[k], 1, 0, 0, SYNC_START);
            if (k) continue;
            if (retry) record(j, actor[k], 1, IO_ERROR | DROP, 0, IO_FAILED);
            else record(j, WRITER, 1, OOM, ~value, NO_MEMORY);
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3], mode = reports % 3;
        reports /= 3;
        if (mode != 2) saved[k] = cutoff[k];
        if (!mode) heard[k] = !k && retry && bug ? 2 : cutoff[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, actor[k], i+1, mode == 2 ? IO_ERROR : mode ? DROP : 0, 0,
               mode == 2 ? IO_FAILED : mode ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
}

static void cascading_handoffs(void)
{
    _Static_assert(STEPS == 6*10+4, "six handoffs and final repair");
    unsigned cases = 0, events = 0, stops[7] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned a = 0; a < 27; ++a)
    for (unsigned b = 0; b < 27; ++b)
    for (unsigned retry = 0; retry < 8; ++retry)
    for (unsigned timing = 0; timing < 4; ++timing) {
        unsigned reports[] = {a, b, (a+b)%27};
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned e = 0; e < 6; ++e) {
                /* In the second pass exchange successes with errors,
                   keeping dropped replies and reversing retry choices. */
                unsigned mode = reports[e%3];
                bool delayed = (timing >> (e%2)) & 1;
                bool failed = (retry >> (e%3)) & 1;
                handoff(j, e, permutations[submit], permutations[finish], delayed,
                        failed != (e >= 3), e < 3 ? mode : 26-mode, bug);
                if (j->ack > j->durable) { stop = e+1; break; }
            }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            if (!stop) {
                j->ack = j->durable;
                for (unsigned k = SYNC_A; k <= SYNC_C; ++k) record(j, k, 1, IO_ERROR, 0, IDLE);
                record(j, REBOOT, 1, 0, 0, RECOVER);
            }
            enum Finding expected = stop ? LOST_PREFIX : HOLDS;
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == expected);
            CHECK(t.count == (stop ? 10*stop : STEPS) && t.count == j->s.count);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, j->expected+i, sizeof(Event)));
            /* Replay both sides of the final crash, even if loss stopped
               the mutant several epochs before that input boundary. */
            split_replay(WAL, bug, &plans[0].s, 59+(cases&1), &t, expected);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 839808 && events == 101120544 && stops[0] == 627828);
    CHECK(stops[1] == 38880 && stops[2] == 37080 && stops[3] == 35316);
    CHECK(stops[4] == 35274 && stops[5] == 33480 && stops[6] == 31950);
    printf("cascading_handoffs=%u events=%u surviving=%u losses=%u,%u,%u,%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3], stops[4], stops[5], stops[6]);
}

/* A partition strands an outstanding sync on one replica. Its retry
   overlaps a second write and two more submissions. After a third write,
   reconnect one of the three replicas for two turns. A pending completion
   persists its OLD cutoff, whereas a dropped notification leaves the
   replica free to submit and persist the NEW suffix. */
static bool reconnect(Journal *j, unsigned epoch, const unsigned submit[3],
                      const unsigned finish[3], unsigned reports, unsigned heal,
                      unsigned delay, bool inject)
{
    unsigned base = j->end, marker = ((epoch+1) << 24) | (base << 8);
    unsigned actor[3], saved[3] = {0}, heard[3] = {0}, mode[3];
    const unsigned cutoff[] = {1, 2, 2};
    for (unsigned i = 0; i < 3; ++i) {
        actor[i] = SYNC_A + submit[(epoch+i)%3];
        mode[i] = reports % 3;
        reports /= 3;
    }
    j->tail[++j->end] = marker+1;
    record(j, WRITER, 1, 0, marker+1, APPEND);
    record(j, actor[0], 1, 0, 0, SYNC_START);
    record(j, actor[0], 1, IO_ERROR, 0, IO_FAILED);
    record(j, actor[0], delay, IO_ERROR, 0, delay == 1 ? BACKOFF : IO_FAILED);
    j->tail[++j->end] = marker+2;
    record(j, WRITER, 1, 0, marker+2, APPEND);
    record(j, actor[1], 1, 0, 0, SYNC_START);
    record(j, actor[2], 1, 0, 0, SYNC_START);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        if (mode[k] != 2) saved[k] = cutoff[k];
        if (!mode[k]) heard[k] = !k && inject ? 2 : cutoff[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, actor[k], 1, mode[k] == 2 ? IO_ERROR : mode[k] ? DROP : 0, 0,
               mode[k] == 2 ? IO_FAILED : mode[k] ? DROPPED : SYNCED);
    }
    j->tail[++j->end] = marker+3;
    record(j, WRITER, 1, 0, marker+3, APPEND);
    unsigned k = (heal+epoch)%3;
    bool pending = mode[k] == 2;
    for (unsigned turn = 0; turn < 2; ++turn) {
        if (turn == (unsigned)pending) {
            record(j, actor[k], 1, 0, 0, SYNC_START);
            continue;
        }
        saved[k] = pending ? cutoff[k] : 3;
        heard[k] = inject ? 3 : saved[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, actor[k], 1, 0, 0, SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    if (j->ack > j->durable) return false;
    j->ack = j->durable;
    for (unsigned i = 1; i <= 2; ++i)
        record(j, actor[(k+i)%3], 1, IO_ERROR | DROP, 0, IDLE);
    return true;
}

static void check_repairs(const Journal *j, const Trace *t, bool bug)
{
    for (unsigned i = 0; i < t->count; ++i) {
        const Event *got = t->events+i, *want = j->expected+i;
        CHECK(got->now == want->now);
        CHECK(got->outcome == want->outcome);
        CHECK(got->state[0] == want->state[0]);
        CHECK(got->state[1] == want->state[1]);
        CHECK(got->state[2] == want->state[2]);
        CHECK(got->state[3] == want->state[3]);
        if (i) CHECK(got->state[1] >= t->events[i-1].state[1]);
        if (!bug) CHECK(got->state[2] <= got->state[1] && got->state[1] <= got->state[0]);
    }
}

static void partition_healing(void)
{
    _Static_assert(STEPS == 4*16, "four rejoin epochs");
    unsigned cases = 0, events = 0, stops[5] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned a = 0; a < 27; ++a)
    for (unsigned b = 0; b < 27; ++b)
    for (unsigned heal = 0; heal < 3; ++heal)
    for (unsigned delay = 1; delay <= 4; ++delay) {
        unsigned reports[] = {a, b, 26-b, 26-a};
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned i = 0; i < 4; ++i)
                if (!reconnect(j, i, permutations[submit], permutations[finish],
                               reports[i], heal, delay, bug)) {
                    stop = i+1;
                    break;
                }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == j->s.count && t.count == (stop ? 16*stop-2 : STEPS));
            check_repairs(j, &t, bug);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 314928 && events == 37368000);
    CHECK(stops[0] == 208656 && stops[1] == 31104 && stops[2] == 28080);
    CHECK(stops[3] == 21168 && stops[4] == 25920);
    printf("partition_healing=%u events=%u surviving=%u losses=%u,%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3], stops[4]);
}

/* Three different snapshots precede the partition. After a fourth append,
   only the failed disks still have flights to complete. The rest start a
   new snapshot. Append again between the two sweeps: pending retries can
   now start a fifth snapshot but cannot finish it before the crash. */
static bool repair_sweeps(Journal *j, unsigned epoch, const unsigned *submit,
                          const unsigned *finish, const unsigned *heal,
                          unsigned outcomes, unsigned drops, unsigned turns, bool bug)
{
    unsigned base = j->end, tag = ((epoch+1) << 28) | (base << 12);
    unsigned disk[3], saved[3] = {0}, heard[3] = {0}, mode[3];
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        mode[k] = outcomes%3;
        outcomes /= 3;
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        record(j, disk[k], 1, 0, 0, SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        if (mode[k] != 2) saved[k] = k+1;
        if (!mode[k]) heard[k] = k+1;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, mode[k] == 2 ? IO_ERROR : mode[k] ? DROP : 0, 0,
               mode[k] == 2 ? IO_FAILED : mode[k] ? DROPPED : SYNCED);
    }
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    for (unsigned i = 0; i < turns; ++i) {
        if (i == 3) {
            j->tail[++j->end] = tag+5;
            record(j, WRITER, 1, 0, tag+5, APPEND);
            continue;
        }
        /* Reverse the repair order after the fifth append. At least two
           ticks have passed since any error, even on the first turn. */
        unsigned k = heal[i < 3 ? i : 6-i];
        bool retry = mode[k] == 2;
        if (retry != (i < 3)) {
            record(j, disk[k], 1, 0, 0, SYNC_START);
            continue;
        }
        bool lost = drops & (1u << k);
        saved[k] = retry ? k+1 : 4;
        if (!lost) heard[k] = retry && bug ? 4 : saved[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    if (j->ack > j->durable) return false;
    /* No old completion, timer or unreported write survives repair. */
    j->ack = j->durable;
    for (unsigned i = 0; i < 3; ++i)
        record(j, disk[heal[i]], 1, IO_ERROR | DROP, 0, IDLE);
    return true;
}

static void staggered_repairs(void)
{
    _Static_assert(3*21 <= STEPS, "three repair cycles");
    unsigned cases = 0, events = 0, stops[4] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned heal = 0; heal < 6; ++heal)
    for (unsigned a = 0; a < 27; ++a)
    for (unsigned b = 0; b < 27; ++b) {
        /* Require a pending retry in each of the first two epochs. */
        if ((a%3 != 2 && a/3%3 != 2 && a/9 != 2) ||
            (b%3 != 2 && b/3%3 != 2 && b/9 != 2)) continue;
        for (unsigned mask = 0; mask < 8; ++mask) {
            unsigned failures[] = {a,b,26}, drops[] = {mask,7-mask,0};
            unsigned cut = (a+2*b+mask)%8;
            Journal plans[2] = {0};
            for (unsigned bug = 0; bug < 2; ++bug) {
                Journal *j = &plans[bug];
                unsigned stop = 0;
                for (unsigned i = 0; i < 3; ++i) {
                    if (!repair_sweeps(j, i, permutations[submit], permutations[finish],
                                       permutations[heal], failures[i], drops[i],
                                       i == 2 ? cut : 7, bug)) {
                        stop = i+1;
                        break;
                    }
                }
                CHECK(bug || !stop);
                if (bug) ++stops[stop];
                Trace t;
                CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
                CHECK(t.count == j->s.count);
                CHECK(t.count == (stop && stop < 3 ? stop*21-3 : 56+cut-(stop ? 3 : 0)));
                check_repairs(j, &t, bug);
                events += t.count;
            }
            ++cases;
        }
    }
    CHECK(cases == 623808 && events == 65855160 && stops[0] == 95256);
    CHECK(stops[1] == 123120 && stops[2] == 117072 && stops[3] == 288360);
    printf("staggered_repairs=%u events=%u surviving=%u losses=%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3]);
}

/* Strand three different snapshots in backoff, then place a competing
   append before or between the retries. A second sweep submits the new
   tail on all disks, but only one can finish before the crash. Recovery
   compacts the journal to the durable prefix; the next epoch overwrites
   any discarded suffix with different records. */
static bool resume_flights(Journal *j, unsigned epoch, const unsigned *submit,
                           const unsigned *heal, const unsigned *renew, unsigned last,
                           unsigned late, unsigned drops, unsigned turns, bool bug)
{
    unsigned base = j->end, tag = ((epoch+1) << 24) | (base << 8);
    unsigned disk[3], saved[3] = {0}, heard[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        /* The first disk turn reports the repaired quorum. */
        j->ack = base;
        record(j, disk[k], 1, 0, 0, SYNC_START);
        record(j, disk[k], 1, IO_ERROR, 0, IO_FAILED);
        record(j, disk[k], 1, DROP, 0, BACKOFF);
    }
    for (unsigned i = 0; i < turns; ++i) {
        if (i == late) {
            j->tail[++j->end] = tag+4;
            record(j, WRITER, 1, 0, tag+4, APPEND);
        }
        if (i >= 3 && i < 6) {
            record(j, disk[renew[i-3]], 1, 0, 0, SYNC_START);
            continue;
        }
        unsigned k = i < 3 ? heal[i] : last;
        bool lost = i < 3 && (drops & (1u << k));
        saved[k] = i < 3 ? k+1 : 4;
        if (!lost) heard[k] = bug && i < 3 ? j->end-base : saved[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->durable;
}

static void interrupted_renewals(void)
{
    _Static_assert(3*21 <= STEPS, "three interrupted renewals");
    unsigned cases = 0, events = 0, stops[4] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned heal = 0; heal < 6; ++heal)
    for (unsigned renew = 0; renew < 6; ++renew)
    for (unsigned last = 0; last < 3; ++last)
    for (unsigned late = 0; late <= 2; late+=2)
    for (unsigned mask = 0; mask < 64; ++mask)
    for (unsigned cut = 1; cut <= 7; ++cut) {
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned i = 0; i < 3; ++i) {
                unsigned drops = (mask >> (3*i)) & 7;
                if (!resume_flights(j, i, permutations[submit], permutations[heal],
                                    permutations[renew], last, i == 1 ? 2-late : late,
                                    drops, i == 2 ? cut : 7, bug)) {
                    stop = i+1;
                    break;
                }
            }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == j->s.count);
            CHECK(t.count == (stop && stop < 3 ? 21*stop : 55+cut+(cut > late)));
            check_repairs(j, &t, bug);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 580608 && events == 53055936 && stops[0] == 13248);
    CHECK(stops[1] == 354816 && stops[2] == 149184 && stops[3] == 63360);
    printf("interrupted_renewals=%u events=%u surviving=%u losses=%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3]);
}

/* Replace exactly two of three expired snapshot flights. The first
   replacement stalls in backoff while a fifth record arrives. An old
   acknowledgment can then combine with a reply from either replacement.
   A reboot must recover the median stored prefix, not the median reply. */
static bool renew_pair(Journal *j, unsigned epoch, const unsigned *submit,
                       const unsigned *finish, const unsigned *renew, unsigned race,
                       unsigned drops, unsigned faults, unsigned turns, bool bug)
{
    unsigned base = j->end, tag = ((epoch+1) << 28) | (base << 8);
    unsigned disk[3], saved[3] = {0}, heard[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[k];
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        record(j, disk[k], 1, 0, 0, SYNC_START);
        record(j, disk[k], 1, IO_ERROR, 0, IO_FAILED);
    }
    for (unsigned i = 0; i <= 3; ++i) {
        if (i == race) {
            j->tail[++j->end] = tag+4;
            record(j, WRITER, 1, 0, tag+4, APPEND);
        }
        if (i == 3) break;
        unsigned k = finish[(epoch+i)%3];
        bool lost = drops & (1u << k);
        saved[k] = k+1;
        if (!lost) heard[k] = bug ? j->end-base : saved[k];
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 2, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
    }
    unsigned first = renew[epoch], second = renew[(epoch+1)%3];
    record(j, disk[first], 1, 0, 0, SYNC_START);
    record(j, disk[second], 1, 0, 0, SYNC_START);
    record(j, disk[first], 1, IO_ERROR, 0, IO_FAILED);
    j->tail[++j->end] = tag+5;
    record(j, WRITER, 1, 0, tag+5, APPEND);
    if (turns >= 1) {
        bool lost = faults & 1;
        saved[first] = 4;
        if (!lost) heard[first] = bug ? 5 : 4;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[first], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
    }
    if (turns == 2) {
        bool failed = faults & 2;
        if (!failed) saved[second] = heard[second] = 4;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[second], 1, failed ? IO_ERROR : 0, 0, failed ? IO_FAILED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    if (j->ack > j->end) return false;
    /* Repair clears the second disk's flight, even after IO_FAILED. */
    j->ack = j->end;
    record(j, disk[second], 1, 0, 0, IDLE);
    return true;
}

static void paired_renewals(void)
{
    _Static_assert(3*21 <= STEPS, "three paired renewals");
    unsigned cases = 0, events = 0, stops[4] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned renew = 0; renew < 6; ++renew)
    for (unsigned race = 0; race < 4; ++race)
    for (unsigned mask = 0; mask < 64; ++mask)
    for (unsigned faults = 0; faults < 4; ++faults)
    for (unsigned cut = 0; cut <= 2; ++cut) {
        /* Drop the final reply from each disk whose previous two
           delivery outcomes agreed. Rotate the pair on every reboot. */
        unsigned drops[] = {mask&7, mask>>3, 7^(mask&7)^(mask>>3)};
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned i = 0; i < 3; ++i)
                if (!renew_pair(j, i, permutations[submit], permutations[finish],
                                permutations[renew], race, drops[i], faults,
                                i == 2 ? cut : 2, bug)) {
                    stop = i+1;
                    break;
                }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == j->s.count);
            CHECK(t.count == (stop && stop < 3 ? 21*stop-1 : 61+cut-!!stop));
            check_repairs(j, &t, bug);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 663552 && events == 74899836);
    CHECK(stops[0] == 304956 && stops[1] == 135936);
    CHECK(stops[2] == 72432 && stops[3] == 150228);
    printf("paired_renewals=%u events=%u surviving=%u losses=%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3]);
}

/* After each failure, a disk retries before, at or after the deadline.
   Race a write against the next pass. A disk may then finish a delayed
   retry, start a fresh snapshot, or replay a missing reply. No fresh
   snapshot can complete before the crash, so rank only the original three. */
static bool skewed_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                         const unsigned *finish, const unsigned *heal, unsigned skew,
                         unsigned drops, unsigned race, unsigned limit, bool bug)
{
    unsigned base = j->end, tag = ((epoch+1) << 24) | (base << 8);
    unsigned disk[3], saved[3] = {0}, heard[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        record(j, disk[k], 1, 0, 0, SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(epoch+i)%3];
        unsigned delay = skew & (1u << k) ? 1 : 2+(k+epoch)%3;
        bool lost = drops & (1u << k);
        record(j, disk[k], 1, IO_ERROR, 0, IO_FAILED);
        if (delay >= 2) {
            saved[k] = k+1;
            if (!lost) heard[k] = bug ? 3 : saved[k];
        }
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], delay, lost ? DROP : 0, 0,
               delay < 2 ? BACKOFF : lost ? DROPPED : SYNCED);
    }
    for (unsigned i = 0; i <= limit; ++i) {
        if (i == race) {
            j->tail[++j->end] = tag+4;
            record(j, WRITER, 1, 0, tag+4, APPEND);
        }
        if (i == limit) break;
        unsigned k = heal[(epoch+i)%3];
        bool lost = !saved[k] && (drops & (1u << k));
        enum Outcome result;
        if (!saved[k]) {
            saved[k] = k+1;
            if (!lost) heard[k] = bug ? j->end-base : saved[k];
            result = lost ? DROPPED : SYNCED;
        } else if (base+saved[k] < j->end) result = SYNC_START;
        else if (!heard[k]) {
            heard[k] = saved[k];
            result = SYNCED;
        } else result = IDLE;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 2, lost ? DROP : 0, 0, result);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    if (j->ack > j->end) return false;
    j->ack = j->end;
    record(j, disk[heal[(epoch+2)%3]], 1, IO_ERROR | DROP, 0, IDLE);
    return true;
}

static void skewed_retries(void)
{
    _Static_assert(3*18 <= STEPS, "three retry epochs");
    unsigned cases = 0, events = 0, stops[4] = {0};
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned heal = 0; heal < 6; ++heal)
    for (unsigned skew = 0; skew < 8; ++skew)
    for (unsigned mask = 0; mask < 64; ++mask)
    for (unsigned cut = 2; cut <= 3; ++cut)
    for (unsigned race = 0; race <= cut; ++race) {
        unsigned drops[] = {mask&7, mask>>3, (mask&7)^(mask>>3)};
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned i = 0; i < 3; ++i)
                if (!skewed_epoch(j, i, permutations[submit], permutations[finish],
                                  permutations[heal], skew, drops[i], race,
                                  i == 2 ? cut : 3, bug)) {
                    stop = i+1;
                    break;
                }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == j->s.count);
            CHECK(t.count == (stop && stop < 3 ? 18*stop-1 : 51+cut-!!stop));
            check_repairs(j, &t, bug);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 774144 && events == 63683568);
    CHECK(stops[0] == 59760 && stops[1] == 428544);
    CHECK(stops[2] == 187776 && stops[3] == 98064);
    printf("skewed_retries=%u events=%u surviving=%u losses=%u,%u,%u\n",
           cases, events, stops[0], stops[1], stops[2], stops[3]);
}

/* A lost reply normally triggers a replay. Append a fourth entry before
   any replay: every disk must instead take a second snapshot. Race a
   fifth write against the new submissions. Recover with a mixture of
   blocked retries, lost replies and completions at or past the deadline. */
static bool rotation_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                           const unsigned *finish, const unsigned *repair,
                           unsigned partition, unsigned modes, unsigned race, bool bug)
{
    unsigned base = j->end, tag = (epoch+1) << 24;
    unsigned disk[3], saved[3] = {0}, heard[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        /* Reboot repaired every replica, but the client only learns
           that prefix on its first sync, not on the preceding write. */
        j->ack = base;
        record(j, disk[k], 1, 0, 0, SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        bool lost = partition & (1u << k);
        saved[k] = k+1;
        if (!lost) heard[k] = k+1;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
    }
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(i+epoch)%3];
        unsigned mode = ((modes >> (2*k)) + epoch) % 4;
        unsigned cutoff = j->end - base;
        record(j, disk[k], 1, 0, 0, SYNC_START);
        if (i == race) {
            j->tail[++j->end] = tag+5;
            record(j, WRITER, 1, 0, tag+5, APPEND);
        }
        record(j, disk[k], 1, IO_ERROR, 0, IO_FAILED);
        if (mode) saved[k] = cutoff;
        if (mode >= 2) heard[k] = bug ? j->end-base : cutoff;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], !mode ? 1 : mode == 3 ? 4 : 2, mode == 1 ? DROP : 0, 0,
               !mode ? BACKOFF : mode == 1 ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

/* Retry all three snapshots, then give a failed writer another chance
   between two repair passes. A second I/O error renews the two-tick
   backoff. Even an unsuccessful append advances its clock, but only a
   successful one can force a fresh submission instead of a lost reply. */
static bool writer_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                         const unsigned *finish, const unsigned *repair,
                         unsigned faults, unsigned modes, unsigned late, bool bug)
{
    static const unsigned fault[] = {IO_ERROR, IO_ERROR|OOM, IO_ERROR|OOM|DROP};
    static const enum Outcome failure[] = {IO_FAILED, NO_MEMORY, DROPPED};
    unsigned base = j->end, tag = (epoch+1) << 24;
    unsigned disk[3], saved[3] = {0}, heard[3] = {0}, pending[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        j->ack = base;
        record(j, disk[k], 1, 0, 0, SYNC_START);
    }
    unsigned blocked = 3;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        unsigned mode = ((modes >> (2*k)) + epoch) % 4;
        static const unsigned retry[] = {0,IO_ERROR|DROP,DROP,0};
        static const enum Outcome result[] = {BACKOFF,IO_FAILED,DROPPED,SYNCED};
        record(j, disk[k], 1, IO_ERROR, 0, IO_FAILED);
        if (mode >= 2) saved[k] = k+1;
        if (mode == 3) heard[k] = bug ? 3 : k+1;
        if (mode == 1 && i == 2 && late) blocked = k;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], mode+1, retry[mode], 0, result[mode]);
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (i == 2*late) {
            bool failed = faults & (1u << epoch);
            if (!failed) j->tail[++j->end] = tag+4;
            record(j, WRITER, 1, failed ? fault[epoch] : 0, tag+4, failed ? failure[epoch] : APPEND);
        }
        unsigned k = repair[(i+epoch)%3], current = j->end-base;
        enum Outcome result;
        if (!i && k == blocked) {
            result = BACKOFF;
            pending[k] = k+1;
        } else if (!saved[k]) {
            saved[k] = k+1;
            heard[k] = bug ? current : saved[k];
            result = SYNCED;
        } else if (saved[k] < current) {
            pending[k] = current;
            result = SYNC_START;
        } else if (!heard[k]) {
            heard[k] = saved[k];
            result = SYNCED;
        } else result = IDLE;
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, 0, 0, result);
    }
    /* A blocked retry can now overreport the latest write. A second
       snapshot can only cover the tail seen during the first pass. */
    j->tail[++j->end] = tag+5;
    record(j, WRITER, 1, 0, tag+5, APPEND);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(2-i+epoch)%3];
        if (pending[k]) {
            heard[k] = bug && !saved[k] ? j->end-base : pending[k];
            saved[k] = pending[k];
        }
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, 0, 0, pending[k] ? SYNCED : SYNC_START);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

/* Delay the replies as a batch, then retry in reverse order. The last
   failure can still be in backoff. At the fourth write each disk has a
   pending old snapshot, a pending refresh, or a durable prefix. Race
   write five against their completions and drop replies independently. */
static bool batch_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                        const unsigned *finish, const unsigned *repair,
                        unsigned drops, unsigned modes, unsigned race, bool bug)
{
    unsigned base = j->end, tag = (epoch+1) << 24;
    unsigned disk[3], mode[3], saved[3] = {0}, heard[3] = {0};
    for (unsigned k = 0; k < 3; ++k) {
        disk[k] = SYNC_A + submit[(k+epoch)%3];
        mode[k] = ((modes >> (2*k)) + epoch) % 4;
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        j->ack = base;
        record(j, disk[k], 1, 0, 0, SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        if (!mode[k]) saved[k] = k+1;
        j->durable = base + votes(saved);
        record(j, disk[k], 1, mode[k] ? IO_ERROR : DROP, 0, mode[k] ? IO_FAILED : DROPPED);
    }
    /* Only the longest prefix can replay a lost reply here. The shorter
       ones have to resubmit instead, without inheriting the old failure. */
    unsigned pending[3] = {0};
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(2-i+epoch)%3];
        unsigned fault = 0, ticks = 2 + (i+epoch)%3;
        enum Outcome result;
        if (!mode[k] && k < 2) {
            pending[k] = 3;
            result = SYNC_START;
        } else if (mode[k] == 1) {
            pending[k] = k+1;
            ticks = 1;
            fault = IO_ERROR;
            result = i ? IO_FAILED : BACKOFF;
        } else {
            saved[k] = k+1;
            if (mode[k] == 2) fault = DROP;
            else heard[k] = bug ? 3 : k+1;
            result = fault ? DROPPED : SYNCED;
        }
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], ticks, fault, 0, result);
    }
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    for (unsigned pass = 0; pass < 2; ++pass)
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[((pass ? 2-i : i)+epoch)%3];
        bool lost = pending[k] && (drops & (1u << k));
        enum Outcome result;
        if (pending[k]) {
            saved[k] = pending[k];
            bool retried = !pass && mode[k] == 1;
            if (!lost) heard[k] = bug && retried ? j->end-base : saved[k];
            pending[k] = 0;
            result = lost ? DROPPED : SYNCED;
        } else {
            pending[k] = j->end-base;
            result = SYNC_START;
        }
        j->durable = base + votes(saved);
        j->ack = base + votes(heard);
        record(j, disk[k], 1, lost ? DROP : 0, 0, result);
        if (!pass && i == race) {
            j->tail[++j->end] = tag+5;
            record(j, WRITER, 1, 0, tag+5, APPEND);
        }
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

typedef struct {
    unsigned disk[3], mode[3], saved[3], heard[3];
} Snapshots;

/* Launch three different prefixes. Modes 0 and 1 complete the first
   I/O, but only 0 delivers its reply. Modes 2 and 3 need a retry,
   with the reply dropped for 2 and delivered for 3. */
static Snapshots first_snapshots(Journal *j, unsigned epoch, const unsigned *submit,
                                 const unsigned *finish, unsigned modes)
{
    Snapshots b = {0};
    unsigned base = j->end, tag = (epoch+1) << 24;
    for (unsigned k = 0; k < 3; ++k) {
        b.disk[k] = SYNC_A + submit[(k+epoch)%3];
        b.mode[k] = ((modes >> (2*k)) + epoch) % 4;
        j->tail[++j->end] = tag+k+1;
        record(j, WRITER, 1, 0, tag+k+1, APPEND);
        j->ack = base;
        record(j, b.disk[k], 1, 0, 0, SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        bool lost = b.mode[k] == 1, failed = b.mode[k] >= 2;
        if (!failed) b.saved[k] = k+1;
        if (!lost && !failed) b.heard[k] = k+1;
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 1, failed ? IO_ERROR : lost ? DROP : 0, 0,
               failed ? IO_FAILED : lost ? DROPPED : SYNCED);
    }
    return b;
}

/* Race the fourth write against a lost reply. An up-to-date replica
   can replay its reply without I/O, even on a failing disk. A laggard
   must submit another snapshot instead. After write five, fail these
   second snapshots and retry in reverse order, one tick early for the
   last failure. Other replicas can commit the entire tail. */
static bool reply_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                        const unsigned *finish, const unsigned *repair,
                        unsigned drops, unsigned modes, unsigned race, bool bug)
{
    unsigned base = j->end, tag = (epoch+1) << 24;
    Snapshots b = first_snapshots(j, epoch, submit, finish, modes);
    unsigned refresh[3] = {0};
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(i+epoch)%3], current = j->end-base;
        unsigned fault = b.mode[k] < 2 ? IO_ERROR : b.mode[k] == 2 ? DROP : 0;
        enum Outcome result;
        if (!b.saved[k]) {
            b.saved[k] = k+1;
            if (!fault) b.heard[k] = bug ? current : b.saved[k];
            result = fault ? DROPPED : SYNCED;
        } else if (b.saved[k] < current) {
            refresh[k] = current;
            result = SYNC_START;
        } else if (b.heard[k]) result = IDLE;
        else {
            b.heard[k] = b.saved[k];
            result = SYNCED;
        }
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 2, fault, 0, result);
        if (i == race) {
            j->tail[++j->end] = tag+4;
            record(j, WRITER, 1, 0, tag+4, APPEND);
        }
    }
    j->tail[++j->end] = tag+5;
    record(j, WRITER, 1, 0, tag+5, APPEND);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        record(j, b.disk[k], 1, IO_ERROR|DROP, 0, refresh[k] ? IO_FAILED : SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(2-i+epoch)%3];
        bool blocked = !i && refresh[k], lost = drops & (1u << k);
        if (!blocked) {
            b.saved[k] = refresh[k] ? refresh[k] : 5;
            if (!lost) b.heard[k] = bug ? 5 : b.saved[k];
        }
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 1, lost ? DROP : 0, 0, blocked ? BACKOFF : lost ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

/* Reboot with some writes still in flight. Poll the last disk before
   overwriting any discarded suffix: repair clears both the pending I/O
   and any unreported completion. Only this poll tells the client about
   the repaired prefix. A second crash tests the new snapshots alone. */
static bool reboot_epoch(Journal *j, unsigned epoch, const unsigned *submit,
                         const unsigned *finish, const unsigned *repair,
                         unsigned drops, unsigned modes, unsigned race, bool bug)
{
    static const unsigned faults[] = {0, DROP, IO_ERROR, IO_ERROR|DROP};
    static const enum Outcome results[] = {SYNCED, DROPPED, IO_FAILED, IO_FAILED};
    unsigned disk[3], order[3], mode[3], cutoff[3];
    for (unsigned i = 0; i < 3; ++i) {
        disk[i] = SYNC_A + submit[(i+epoch)%3];
        order[i] = finish[(i+epoch)%3];
        mode[i] = ((modes >> (2*i)) + epoch) % 4;
    }
    for (unsigned pass = 0; pass < 2; ++pass) {
        unsigned base = j->end, tag = ((epoch+1) << 24) + 2*pass;
        unsigned saved[3] = {0}, heard[3] = {0};
        j->tail[++j->end] = tag+1;
        record(j, WRITER, 1, 0, tag+1, APPEND);
        j->ack = base;
        for (unsigned i = 0; i < 3; ++i) {
            unsigned k = pass ? repair[(i+epoch)%3] : i;
            cutoff[k] = j->end-base;
            record(j, disk[k], 1, 0, 0, SYNC_START);
            if (i == (pass ? 2-race : race)) {
                j->tail[++j->end] = tag+2;
                record(j, WRITER, 1, 0, tag+2, APPEND);
            }
        }
        /* The second pass fails the last two submissions to finish.
           Retry them in reverse order, so only the first retry can be
           one tick short of its deadline. */
        for (unsigned i = 0; i < (pass ? 5u : 3u); ++i) {
            unsigned k = order[i < 3 ? i : 5-i];
            unsigned outcome = mode[k];
            if (pass) outcome = i == 1 || i == 2 ? 2 : (drops >> k)&1;
            bool early = i == 3 && mode[k] == 3;
            if (!early && outcome < 2) saved[k] = cutoff[k];
            if (!early && !outcome) heard[k] = bug && i >= 3 ? 2 : cutoff[k];
            j->durable = base + votes(saved);
            j->ack = base + votes(heard);
            record(j, disk[k], i == 3 && !early ? 2 : 1, faults[outcome], 0,
                   early ? BACKOFF : results[outcome]);
        }
        j->end = j->durable;
        record(j, REBOOT, 1, 0, 0, RECOVER);
        if (!pass) {
            CHECK(j->ack <= j->end);
            j->ack = j->end;
            record(j, disk[order[2]], 1, IO_ERROR|DROP, 0, IDLE);
        }
    }
    return j->ack <= j->end;
}

/* Give each replica two consecutive turns. A successful first write
   lets it submit a refresh and fail that refresh. A failed first write
   spends the same turns retrying and submitting instead. Race another
   append between the turns: only the second path can snapshot it. */
static bool paired_turns(Journal *j, unsigned epoch, const unsigned *submit,
                         const unsigned *finish, const unsigned *repair,
                         unsigned drops, unsigned modes, unsigned race, bool bug)
{
    unsigned base = j->end, tag = (epoch+1) << 24, cutoff[3];
    Snapshots b = first_snapshots(j, epoch, submit, finish, modes);
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(i+epoch)%3];
        if (b.mode[k] < 2) {
            cutoff[k] = j->end-base;
            record(j, b.disk[k], 1, 0, 0, SYNC_START);
        } else {
            bool lost = b.mode[k] == 2;
            b.saved[k] = k+1;
            if (!lost) b.heard[k] = bug ? j->end-base : k+1;
            j->durable = base + votes(b.saved);
            j->ack = base + votes(b.heard);
            record(j, b.disk[k], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
        }
        if (i == race) {
            j->tail[++j->end] = tag+5;
            record(j, WRITER, 1, 0, tag+5, APPEND);
        }
        if (b.mode[k] < 2) record(j, b.disk[k], 1, IO_ERROR, 0, IO_FAILED);
        else {
            cutoff[k] = j->end-base;
            record(j, b.disk[k], 1, 0, 0, SYNC_START);
        }
    }
    /* Reverse the visits. Only the last failed refresh is still in backoff. */
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(2-i+epoch)%3];
        bool blocked = !i && b.mode[k] < 2, lost = drops & (1u << k);
        if (!blocked) {
            b.saved[k] = cutoff[k];
            if (!lost) b.heard[k] = bug && b.mode[k] < 2 ? 5 : cutoff[k];
        }
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 1, lost ? DROP : 0, 0, blocked ? BACKOFF : lost ? DROPPED : SYNCED);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

/* Give a replica with a lost first reply a second lost reply. Its last
   turn starts a third snapshot instead of completing a retry. Race the
   fifth append against submits on replicas that failed the first write. */
static bool staggered_turns(Journal *j, unsigned epoch, const unsigned *submit,
                            const unsigned *finish, const unsigned *repair,
                            unsigned drops, unsigned modes, unsigned race, bool bug)
{
    unsigned base = j->end, tag = (epoch+1) << 24, cutoff[3];
    Snapshots b = first_snapshots(j, epoch, submit, finish, modes);
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(i+epoch)%3];
        if (b.saved[k]) {
            cutoff[k] = 4;
            record(j, b.disk[k], 1, 0, 0, SYNC_START);
        } else {
            bool lost = b.mode[k] == 2;
            b.saved[k] = k+1;
            if (!lost) b.heard[k] = bug ? 4 : k+1;
            j->durable = base + votes(b.saved);
            j->ack = base + votes(b.heard);
            record(j, b.disk[k], 1, lost ? DROP : 0, 0, lost ? DROPPED : SYNCED);
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(2-i+epoch)%3];
        if (!b.mode[k]) record(j, b.disk[k], 1, IO_ERROR, 0, IO_FAILED);
        else if (b.mode[k] == 1) {
            b.saved[k] = cutoff[k];
            j->durable = base + votes(b.saved);
            record(j, b.disk[k], 1, DROP, 0, DROPPED);
        } else {
            cutoff[k] = j->end-base;
            record(j, b.disk[k], 1, 0, 0, SYNC_START);
        }
        if (i == race) {
            j->tail[++j->end] = tag+5;
            record(j, WRITER, 1, 0, tag+5, APPEND);
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(2-i+epoch)%3];
        unsigned fault = drops & (1u << k) ? DROP : 0;
        enum Outcome outcome;
        if (b.mode[k] == 1) outcome = SYNC_START;
        else if (!b.mode[k] && !i && k == finish[epoch]) outcome = BACKOFF;
        else {
            b.saved[k] = cutoff[k];
            if (!fault) b.heard[k] = bug && !b.mode[k] ? 5 : cutoff[k];
            outcome = fault ? DROPPED : SYNCED;
        }
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 1, fault, 0, outcome);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

/* The fourth append separates two attempts on each disk. A delayed
   fifth append fails, but its tick can still make the difference between
   an early poll and a completed retry of a three-record snapshot. */
static bool failed_turns(Journal *j, unsigned epoch, const unsigned *submit,
                         const unsigned *finish, const unsigned *repair,
                         unsigned drops, unsigned modes, unsigned late, bool bug)
{
    static const unsigned fault[] = {IO_ERROR, IO_ERROR|OOM, IO_ERROR|OOM|DROP};
    static const enum Outcome failure[] = {IO_FAILED, NO_MEMORY, DROPPED};
    unsigned base = j->end, tag = (epoch+1) << 24;
    Snapshots b = first_snapshots(j, epoch, submit, finish, modes);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = repair[(i+epoch)%3];
        unsigned flags = IO_ERROR|DROP;
        enum Outcome result;
        if (b.mode[k] == 3) {
            flags = 0;
            b.saved[k] = k+1;
            b.heard[k] = bug ? 3 : k+1;
            j->durable = base + votes(b.saved);
            j->ack = base + votes(b.heard);
            result = SYNCED;
        } else if (b.mode[k] == 2) result = IO_FAILED;
        else if (k < 2) result = SYNC_START;
        else result = b.mode[k] ? DROPPED : IDLE;
        record(j, b.disk[k], 2, flags, 0, result);
    }
    j->tail[++j->end] = tag+4;
    record(j, WRITER, 1, 0, tag+4, APPEND);
    /* A repeated error leaves the first snapshot pending. Laggards
       that submitted a refresh before write four fail it here. */
    bool retry[3];
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = finish[(i+epoch)%3];
        retry[k] = b.mode[k] < 2 && k < 2;
        if (b.mode[k] == 2) {
            b.saved[k] = k+1;
            b.heard[k] = bug ? 4 : k+1;
            j->durable = base + votes(b.saved);
            j->ack = base + votes(b.heard);
            record(j, b.disk[k], 1, 0, 0, SYNCED);
        } else record(j, b.disk[k], 1, IO_ERROR|DROP, 0, retry[k] ? IO_FAILED : SYNC_START);
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (i == late) record(j, WRITER, 1, fault[epoch], tag+5, failure[epoch]);
        unsigned k = finish[(2-i+epoch)%3], lost = drops & (1u << k);
        enum Outcome result;
        if (b.mode[k] == 2) result = SYNC_START;
        else if (retry[k] && !i && late) result = BACKOFF;
        else {
            b.saved[k] = retry[k] ? 3 : 4;
            if (!lost) b.heard[k] = bug ? 4 : b.saved[k];
            result = lost ? DROPPED : SYNCED;
        }
        j->durable = base + votes(b.saved);
        j->ack = base + votes(b.heard);
        record(j, b.disk[k], 1, lost ? DROP : 0, 0, result);
    }
    j->end = j->durable;
    record(j, REBOOT, 1, 0, 0, RECOVER);
    return j->ack <= j->end;
}

typedef bool (*Rotation)(Journal *, unsigned, const unsigned *, const unsigned *,
                         const unsigned *, unsigned, unsigned, unsigned, bool);

static void rotations(Rotation epoch, unsigned stops[4], const char *name, unsigned expected)
{
    _Static_assert(3*21 <= STEPS, "three rotations");
    unsigned cases = 0, events = 0;
    for (unsigned submit = 0; submit < 6; ++submit)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned repair = 0; repair < 6; ++repair)
    for (unsigned partition = 0; partition < 8; ++partition)
    for (unsigned modes = 0; modes < 64; ++modes)
    for (unsigned races = 0; races < 8; ++races) {
        Journal plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            Journal *j = &plans[bug];
            unsigned stop = 0;
            for (unsigned i = 0; i < 3; ++i)
                if (!epoch(j, i, permutations[submit], permutations[finish],
                           permutations[repair], partition, modes, (races >> i)&1, bug)) {
                    stop = i+1;
                    break;
                }
            CHECK(bug || !stop);
            if (bug) ++stops[stop];
            Trace t;
            CHECK(run(WAL, bug, &plans[0].s, &t) == (stop ? LOST_PREFIX : HOLDS));
            CHECK(t.count == j->s.count && t.count == 21*(stop ? stop : 3));
            check_repairs(j, &t, bug);
            events += t.count;
        }
        ++cases;
    }
    CHECK(cases == 884736 && events == expected);
    printf("%s=%u events=%u surviving=%u losses=%u,%u,%u\n",
           name, cases, events, stops[0], stops[1], stops[2], stops[3]);
}

static void rotating_partitions(void)
{
    unsigned stops[4] = {0};
    rotations(rotation_epoch, stops, "rotating_partitions", 101606400);
    /* The mutant loses exactly when two replies claim five records
       but fewer than two completed snapshots started after write five. */
    CHECK(stops[0] == 442368 && stops[1] == 165888);
    CHECK(stops[2] == 138240 && stops[3] == 138240);
}

static void writer_retries(void)
{
    unsigned stops[4] = {0};
    rotations(writer_epoch, stops, "writer_retries", 95339664);
    CHECK(stops[0] == 212964 && stops[1] == 287232);
    CHECK(stops[2] == 193968 && stops[3] == 190572);
}

static void batch_retries(void)
{
    unsigned stops[4] = {0};
    rotations(batch_epoch, stops, "batch_retries", 104167728);
    CHECK(stops[0] == 567648 && stops[1] == 122112);
    CHECK(stops[2] == 103824 && stops[3] == 91152);
}

static void reply_retries(void)
{
    unsigned stops[4] = {0};
    rotations(reply_epoch, stops, "reply_retries", 104993784);
    CHECK(stops[0] == 601392 && stops[1] == 111360);
    CHECK(stops[2] == 85992 && stops[3] == 85992);
}

static void reboot_retries(void)
{
    unsigned stops[4] = {0};
    rotations(reboot_epoch, stops, "reboot_retries", 100741536);
    CHECK(stops[0] == 504756 && stops[1] == 202752);
    CHECK(stops[2] == 105696 && stops[3] == 71532);
}

static void paired_refreshes(void)
{
    unsigned stops[4] = {0};
    rotations(paired_turns, stops, "paired_refreshes", 104600160);
    CHECK(stops[0] == 588168 && stops[1] == 117504);
    CHECK(stops[2] == 92448 && stops[3] == 86616);
}

static void staggered_refreshes(void)
{
    unsigned stops[4] = {0};
    rotations(staggered_turns, stops, "staggered_refreshes", 106275456);
    CHECK(stops[0] == 662328 && stops[1] == 85248);
    CHECK(stops[2] == 77184 && stops[3] == 59976);
}

static void failed_refreshes(void)
{
    unsigned stops[4] = {0};
    rotations(failed_turns, stops, "failed_refreshes", 88981200);
    CHECK(stops[0] == 106128 && stops[1] == 410112);
    CHECK(stops[2] == 250992 && stops[3] == 117504);
}

/* Certificates and cache outcomes after source reads 0 and 2. */
static void parent_inputs(CachePlan *p, bool bug, unsigned reads, bool *hit, unsigned *cost)
{
    bool a = bug && (reads & 1), b = bug && (reads & 2);
    cache_step(p, 1, 0, CACHE_HIT, 7, 0);
    cache_step(p, 3, 0, CACHE_HIT, 13, 0);
    lookup_publish(p, 0, reads & 1, a, 3-a, false, true);
    lookup_publish(p, 2, reads & 2, b, 11-b, false, true);
    hit[0] = bug && (reads & 4);
    hit[1] = !b || (reads & 8);
    hit[2] = bug && (reads & 16);
    cost[0] = 15-(a || hit[0]);
    cost[1] = 23+hit[1];
    cost[2] = 28-(b || hit[2]);
}

/* After a parent tries to publish, probe the root while the write is
   either complete or still waiting to retry. A failed write keeps the
   verified cost private. A stale hit bypasses the write entirely, so
   exactly the same probe can start the linker's backoff in that run. */
static void link_during_write(void)
{
    _Static_assert(STEPS >= 2+2*6+3*5+3*5+6, "link/write races");
    unsigned cases = 0, masked = 0, events = 0, deficit[4] = {0};
    for (unsigned lookup = 0; lookup < 6; ++lookup)
    for (unsigned publish = 0; publish < 6; ++publish)
    for (unsigned reads = 0; reads < 32; ++reads)
    for (unsigned writes = 0; writes < 8; ++writes)
    for (unsigned probes = 0; probes < 8; ++probes) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            bool hit[3];
            unsigned cost[3];
            parent_inputs(p, bug, reads, hit, cost);
            unsigned visible = 0;
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[lookup][i], id = j+4;
                bool retry = reads & (4u << j);
                cache_step(p, id, retry ? IO_ERROR : DROP, retry ? IO_FAILED : DROPPED, 0, 0);
                cache_step(p, id, DROP, retry ? BACKOFF : DROPPED, 0, 0);
                cache_step(p, id, 0, hit[j] ? CACHE_HIT : CACHE_MISS, hit[j] ? cost[j] : 0, 0);
                after_lookup(p, id, hit[j], cost[j], OOM, NO_MEMORY);
                after_lookup(p, id, hit[j], cost[j], 0, VERIFY);
                visible += hit[j];
            }
            bool retried = false;
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[publish][i], id = j+4, bit = 1u << j;
                bool failed = (writes & bit) && !hit[j];
                after_lookup(p, id, hit[j], cost[j], writes & bit ? IO_ERROR | DROP : 0,
                             failed ? IO_FAILED : PUBLISH);
                if (!failed && !hit[j]) ++visible;
                unsigned cert = failed ? 0 : cost[j], pending = hit[j] ? 0 : cost[j];
                cache_step(p, id, 0, failed ? BACKOFF : IDLE, cert, pending);
                bool ready = start_lookup(p, 7, probes & bit ? 128 : 0);
                CHECK(ready == (visible == 3));
                if (ready && (probes & bit)) retried = true;
                cache_step(p, id, DROP, failed ? DROPPED : IDLE, cert, pending);
                cache_step(p, id, 0, failed ? PUBLISH : IDLE, cost[j], pending);
                visible += failed;
            }
            unsigned fresh = 9+cost[0]+cost[1]+cost[2];
            bool reuse = fresh == 76 || (bug && retried);
            unsigned root = reuse ? 76 : fresh;
            lookup_publish(p, 7, false, reuse, root, true, true);
            CHECK(root >= 73 && root <= 76 && (bug || root == 76));
            Trace t;
            CHECK(run(CACHE, bug, &p->s, &t) == (root == 76 ? HOLDS : STALE_PROOF));
            CHECK(t.count == p->s.count && p->done == 255);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            events += t.count;
            if (bug) ++deficit[76-root];
            masked += reuse && fresh != 76;
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    /* A probe can mask a bad link iff its read fails at or after the
       last publication required by the three parent lookups. */
    CHECK(cases == 73728 && events == 7225344 && masked == 38304);
    CHECK(deficit[0] == 42912 && deficit[1] == 11376);
    CHECK(deficit[2] == 11376 && deficit[3] == 8064);
    printf("write_races=%u events=%u masked=%u deficits=%u,%u,%u,%u\n",
           cases, events, masked, deficit[0], deficit[1], deficit[2], deficit[3]);
}

/* All three parent writes can be in flight together. Complete them in
   an independent order. The last failed writer may be retried one tick
   too soon; none of the three intervening root probes can see it then. */
static void concurrent_publish(void)
{
    _Static_assert(STEPS >= 2+2*6+3*7+6, "concurrent publications");
    unsigned cases = 0, events = 0, delays = 0, masked = 0, deficit[4] = {0};
    for (unsigned read = 0; read < 6; ++read)
    for (unsigned issue = 0; issue < 6; ++issue)
    for (unsigned finish = 0; finish < 6; ++finish)
    for (unsigned reads = 0; reads < 32; ++reads)
    for (unsigned writes = 0; writes < 8; ++writes)
    for (unsigned probes = 0; probes < 8; ++probes) {
        CachePlan plans[2] = {0};
        for (unsigned bug = 0; bug < 2; ++bug) {
            CachePlan *p = &plans[bug];
            bool hit[3];
            unsigned cost[3];
            parent_inputs(p, bug, reads, hit, cost);
            for (unsigned i = 0; i < 3; ++i)
                CHECK(start_lookup(p, 4+permutations[read][i], reads << 2));
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[read][i];
                cache_step(p, 4+j, 0, hit[j] ? CACHE_HIT : CACHE_MISS, hit[j] ? cost[j] : 0, 0);
                after_lookup(p, 4+j, hit[j], cost[j], 0, VERIFY);
            }
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[issue][i];
                bool fail = writes & (1u << j);
                after_lookup(p, 4+j, hit[j], cost[j], fail ? IO_ERROR : DROP,
                             fail ? IO_FAILED : DROPPED);
            }
            /* Cut at each side of a publication and its root probe. */
            unsigned cut = p->s.count + (reads+probes)%7;
            unsigned first = permutations[finish][0];
            bool delayed = first == permutations[issue][2] && !hit[first] && (writes & (1u << first));
            bool retried = false;
            for (unsigned i = 0; i < 3; ++i) {
                unsigned j = permutations[finish][i];
                after_lookup(p, 4+j, hit[j], cost[j], 0, !i && delayed ? BACKOFF : PUBLISH);
                bool ready = !delayed;
                for (unsigned k = i+1; k < 3; ++k) ready &= hit[permutations[finish][k]];
                bool fail = probes & (1u << i);
                CHECK(start_lookup(p, 7, fail ? 128 : 0) == ready);
                retried |= ready && fail;
            }
            for (unsigned j = 0; j < 3; ++j) {
                bool release = delayed && j == first;
                cache_step(p, 4+j, 0, release ? PUBLISH : IDLE, cost[j], hit[j] ? 0 : cost[j]);
            }
            unsigned fresh = 9+cost[0]+cost[1]+cost[2];
            bool reuse = fresh == 76 || (bug && retried);
            unsigned root = reuse ? 76 : fresh;
            lookup_publish(p, 7, false, reuse, root, true, true);
            CHECK(root >= 73 && root <= 76 && (bug || root == 76));
            Trace t;
            CHECK(run(CACHE, bug, &p->s, &t) == (root == 76 ? HOLDS : STALE_PROOF));
            CHECK(t.count == p->s.count && p->done == 255);
            for (unsigned i = 0; i < t.count; ++i)
                CHECK(!memcmp(t.events+i, p->expected+i, sizeof(Event)));
            split_replay(CACHE, bug, &p->s, cut, &t, root == 76 ? HOLDS : STALE_PROOF);
            events += t.count;
            if (bug) {
                ++deficit[76-root];
                delays += delayed;
                masked += reuse && fresh != 76;
            }
        }
        CHECK(!memcmp(&plans[0].s, &plans[1].s, sizeof(Schedule)));
        ++cases;
    }
    CHECK(cases == 442368 && delays == 30720 && masked == 268608);
    CHECK(events == 80*cases && deficit[0] == 296256 && deficit[1] == 53088);
    CHECK(deficit[2] == 55392 && deficit[3] == 37632);
    printf("concurrent_writes=%u events=%u delayed=%u stale=%u masked=%u\n",
           cases, events, delays, cases-deficit[0], masked);
}

static void regression(enum Workload w)
{
    Schedule s;
    Trace t;
    uint64_t seed;
    CHECK(discover(w, 1000, &seed, &s));
    CHECK(seed == (w == WAL ? 32u : 4u));
    CHECK(!minimal(w, &s));
    shrink(w, &s);
    CHECK(s.count == (w == WAL ? 8u : 17u));
    CHECK(minimal(w, &s));
    CHECK(run(w, true, &s, &t) == (w == WAL ? LOST_PREFIX : STALE_PROOF));
    for (unsigned j = 0; j < s.count; ++j) {
        CHECK(s.steps[j].ticks == 1 && !s.steps[j].value);
        if (s.steps[j].faults) {
            Schedule clean = s;
            clean.steps[j].faults = 0;
            CHECK(run(w, true, &clean, &t) == HOLDS);
        }
    }
}

static void corpus(void)
{
    enum { SEEDS = 8192 };
    unsigned coverage = 0, replayed = 0;
    for (enum Workload w = WAL; w <= CACHE; ++w) {
        unsigned findings = 0;
        for (uint64_t i = 0; i < SEEDS; ++i) {
            uint64_t seed = i == SEEDS - 1 ? UINT64_MAX : i;
            Schedule s, again;
            generate(w, seed, &s);
            generate(w, seed, &again);
            CHECK(s.count == again.count && !memcmp(s.steps, again.steps, sizeof s.steps));
            for (int inject = 0; inject <= 1; ++inject) {
                Trace a, b;
                enum Finding f = run(w, inject, &s, &a);
                CHECK(f == run(w, inject, &again, &b));
                CHECK(a.count == b.count && !memcmp(a.events, b.events, a.count * sizeof(Event)));
                ++replayed;
                if (inject) {
                    CHECK(f == HOLDS || f == (w == WAL ? LOST_PREFIX : STALE_PROOF));
                    findings += f != HOLDS;
                    continue;
                }
                CHECK(f == HOLDS && a.count == STEPS);
                unsigned now = 0;
                for (unsigned j = 0; j < a.count; ++j) {
                    Event e = a.events[j];
                    now += s.steps[j].ticks;
                    CHECK(e.now == now && e.outcome < OUTCOMES);
                    coverage |= 1u << e.outcome;
                    if (w == WAL) CHECK(e.state[2] <= e.state[1] && e.state[1] <= e.state[0]);
                    else check_certificate(s.steps[j].actor,
                                           j ? a.events[j - 1].state[0] : 0, e);
                }
            }
        }
        CHECK(findings);
    }
    CHECK(coverage == (1u << OUTCOMES) - 1);
    printf("replay_deterministic=%u replayed=%u\n", replayed == 4 * SEEDS, replayed);
}

int main(void)
{
    unsigned passed = 0;
#define TEST(expr) do { expr; ++passed; } while (0)
    TEST(ownership());
    TEST(ownership_cuts());
    TEST(trust());
    TEST(invalid());
    TEST(invalid_choices());
    TEST(round_trip_tokens());
    TEST(replication());
    TEST(retry_quorum());
    TEST(parallel_cache());
    TEST(retry_clocks());
    TEST(reordered_syncs());
    TEST(partitions());
    TEST(replace_tail());
    TEST(overlapping_retries());
    TEST(restart_barriers());
    TEST(reordered_epochs());
    TEST(successive_recoveries());
    TEST(abandoned_pair());
    TEST(split_reports());
    TEST(last_turn_recovery());
    TEST(crash_windows());
    TEST(renewed_quorums());
    TEST(cascading_handoffs());
    TEST(partition_healing());
    TEST(staggered_repairs());
    TEST(interrupted_renewals());
    TEST(paired_renewals());
    TEST(skewed_retries());
    TEST(rotating_partitions());
    TEST(writer_retries());
    TEST(batch_retries());
    TEST(reply_retries());
    TEST(reboot_retries());
    TEST(paired_refreshes());
    TEST(staggered_refreshes());
    TEST(failed_refreshes());
    TEST(cache_fan_in());
    TEST(cache_paths());
    TEST(cache_lookahead());
    TEST(publication_barriers());
    TEST(retry_fanout());
    TEST(independent_sources());
    TEST(early_cache_reads());
    TEST(link_during_write());
    TEST(concurrent_publish());
    TEST(regression(WAL));
    TEST(regression(CACHE));
    TEST(corpus());
    printf("tests_passed=%u checks=%" PRIu64 "\n", passed, checks);
}
