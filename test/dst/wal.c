#include "dst.h"

#include <string.h>

typedef struct {
    uint32_t log[STEPS], durable, reported, cutoff, retry_at;
} Replica;

/* The second-longest prefix is recoverable from two out of three disks. */
static unsigned quorum(unsigned a, unsigned b, unsigned c)
{
    unsigned low = a < b ? a : b, high = a < b ? b : a;
    return c < low ? low : c > high ? high : c;
}

static enum Outcome sync_disk(Replica *d, unsigned end, unsigned now, unsigned faults,
                              bool inject)
{
    if (!d->cutoff && d->durable < end) {
        d->cutoff = end; /* Submit a snapshot. Writes may race its completion. */
        return SYNC_START;
    }
    if (now < d->retry_at) return BACKOFF;
    unsigned reply = d->durable;
    if (d->cutoff) {
        if (faults & IO_ERROR) {
            d->retry_at = now + 2;
            return IO_FAILED;
        }
        d->durable = d->cutoff;
        /* Mutant: a retried completion reports the live tail instead. */
        reply = inject && d->retry_at ? end : d->cutoff;
        d->cutoff = d->retry_at = 0;
    } else if (d->reported >= d->durable) return IDLE;
    if (faults & DROP) return DROPPED;
    d->reported = reply;
    return SYNCED;
}

enum Finding wal(bool inject, const Schedule *s, Trace *t)
{
    Replica disk[3] = {0};
    uint32_t proposed[STEPS];
    unsigned now = 0, end = 0, ack = 0, durable = 0;
    for (unsigned i = 0; i < s->count; ++i) {
        Choice c = s->steps[i];
        enum Outcome result;
        now += c.ticks;
        bool lost = false;
        if (c.actor == WRITER) {
            if (c.faults & DROP) result = DROPPED;
            else if (c.faults & OOM) result = NO_MEMORY;
            else if (c.faults & IO_ERROR) result = IO_FAILED;
            else {
                /* Fan out to volatile page caches, not yet stable storage. */
                proposed[end] = c.value;
                for (unsigned j = 0; j < 3; ++j) disk[j].log[end] = c.value;
                ++end;
                result = APPEND;
            }
        } else if (c.actor == REBOOT) {
            result = RECOVER;
            lost = ack > durable;
            end = durable;
            for (unsigned j = 0; j < 3; ++j) {
                Replica *d = &disk[j];
                if (d->durable >= end && memcmp(d->log, proposed, end * sizeof *proposed))
                    lost = true;
            }
            /* Discard uncommitted tails and repair laggards from a survivor. */
            unsigned source = disk[0].durable >= end ? 0 : 1;
            for (unsigned j = 0; j < 3; ++j) {
                Replica *d = &disk[j];
                if (d->durable < end) memcpy(d->log, disk[source].log, end * sizeof *proposed);
                d->reported = d->durable = end;
                d->cutoff = d->retry_at = 0;
            }
        } else {
            result = sync_disk(&disk[c.actor - SYNC_A], end, now, c.faults, inject);
            durable = quorum(disk[0].durable, disk[1].durable, disk[2].durable);
            unsigned reply = quorum(disk[0].reported, disk[1].reported, disk[2].reported);
            if (reply > ack) ack = reply;
        }
        t->events[t->count++] = (Event){now, result, {end, durable, ack, end ? proposed[end - 1] : 0}};
        if (lost) return LOST_PREFIX;
    }
    return HOLDS;
}
