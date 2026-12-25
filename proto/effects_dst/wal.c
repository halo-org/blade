#include "wal.h"

/* This is the program executed by the simulator, not a parallel annotation. */
enum Target {
    SELECT, ADVANCE, SAMPLE, SEND, ALLOC, APPEND, NOW, SYNC, REPLY, CRASH,
    NATIVES, WRITE_RECORD = NATIVES, FLUSH, RECOVER, MAIN
};
static const unsigned requires[] = {
    [SELECT] = SCHED, [ADVANCE] = CLOCK, [SAMPLE] = RNG, [SEND] = NET,
    [ALLOC] = HEAP, [APPEND] = DISK, [NOW] = CLOCK, [SYNC] = DISK,
    [REPLY] = NET, [CRASH] = DISK
};
static const Function actors[] = {
    [WRITE_RECORD - NATIVES] = {
        RNG | NET | HEAP | DISK, 4, { RNG, NET, HEAP, DISK }, 4, {
            { SAMPLE, 1, {0}, 0 }, { SEND, 1, {1}, 0 },
            { ALLOC, 1, {2}, 0 }, { APPEND, 1, {3}, 0 }
        }
    },
    [FLUSH - NATIVES] = {
        CLOCK | DISK | NET, 3, { CLOCK, DISK, NET }, 3, {
            { NOW, 1, {0}, 0 }, { SYNC, 1, {1}, 0 }, { REPLY, 1, {2}, 0 }
        }
    },
    [RECOVER - NATIVES] = { DISK, 1, { DISK }, 1, {{ CRASH, 1, {0}, 0 }} },
    [MAIN - NATIVES] = {
        ALL_EFFECTS, 6, { DISK, NET, CLOCK, RNG, HEAP, SCHED }, 5, {
            { SELECT, 1, {5}, 0 }, { ADVANCE, 1, {2}, 0 },
            { WRITE_RECORD, 4, {3, 1, 4, 0}, WRITER },
            { FLUSH, 3, {2, 0, 1}, FLUSHER },
            { RECOVER, 1, {0}, REBOOT }
        }
    }
};

enum Error init(Model *model, bool inject_bug) {
    static const unsigned root[] = { DISK, NET, CLOCK, RNG, HEAP, SCHED };
    const Program program = {
        requires, sizeof requires / sizeof *requires,
        actors, sizeof actors / sizeof *actors
    };
    model->inject_bug = inject_bug;
    Plan plan;
    enum Error err = lower(&program, root, sizeof root / sizeof *root, &plan);
    if (err) return err;
    if (!plan.count || plan.body[0].op != SELECT) return NO_SCHEDULER;
    model->select = plan.body[0];
    /* Specialize the guarded plan once for each scheduler outcome. */
    for (unsigned a = WRITER; a <= REBOOT; a++) {
        Plan *turn = &model->turns[a];
        turn->count = 0;
        for (size_t j = 1; j < plan.count; j++) {
            Instruction instr = plan.body[j];
            if (!instr.actor || instr.actor == a) turn->body[turn->count++] = instr;
        }
    }
    return OK;
}

typedef struct {
    uint64_t data[STEPS]; /* zero is empty, payloads encoded as 1 + u32 */
    uint32_t end, durable;
    bool fail;
} File;
typedef struct { uint32_t acknowledged; bool drop; } Network;
typedef struct { uint32_t now, delta; } Clock;
typedef struct { uint32_t scratch; bool oom; } Arena;

typedef struct {
    uint32_t cutoff, retry_at; /* private to the asynchronous flusher */
    uint32_t actor, now, value, reply;
    uint32_t *buffer;
    enum Outcome outcome;
} Frame;

/* Host primitives receive only the checked slot. A fault ends the turn. */
static bool perform(unsigned op, void *cap, Frame *f, bool bug) {
    switch (op) {
    case SELECT: f->actor = *(uint32_t *)cap; return true;
    case ADVANCE: {
        Clock *clock = cap;
        clock->now += clock->delta;
        return true;
    }
    case SAMPLE: f->value = *(uint32_t *)cap; return true;
    case SEND:
        if (!((Network *)cap)->drop) return true;
        f->outcome = REQUEST_LOST;
        break;
    case ALLOC: {
        Arena *arena = cap;
        if (arena->oom) {
            f->outcome = OUT_OF_MEMORY;
            break;
        }
        f->buffer = &arena->scratch; /* one record, lifetime of this turn */
        *f->buffer = f->value;
        return true;
    }
    case APPEND: {
        File *file = cap;
        if (file->fail) f->outcome = APPEND_ERROR;
        else {
            file->data[file->end++] = UINT64_C(1) + *f->buffer;
            f->outcome = APPENDED;
        }
        break;
    }
    case NOW: f->now = ((Clock *)cap)->now; return true;
    case SYNC: {
        File *file = cap;
        if (!f->cutoff) {
            if (file->end > file->durable) {
                f->cutoff = file->end;
                f->outcome = BEGIN_SYNC;
            }
        } else if (f->now < f->retry_at) {
            f->outcome = BACKOFF;
        } else if (file->fail) {
            f->retry_at = f->now + 2;
            f->outcome = SYNC_ERROR;
        } else {
            /* Only the snapshot taken at submission is guaranteed durable.
               Inject a retry callback reading the live tail instead. */
            file->durable = f->cutoff;
            f->reply = bug && f->retry_at ? file->end : f->cutoff;
            f->cutoff = f->retry_at = 0;
            return true;
        }
        break;
    }
    case REPLY: {
        Network *net = cap;
        if (net->drop) f->outcome = REPLY_LOST;
        else {
            if (net->acknowledged < f->reply) net->acknowledged = f->reply;
            f->outcome = ACK;
        }
        break;
    }
    case CRASH: {
        File *file = cap;
        for (unsigned i = file->durable; i < file->end; i++) file->data[i] = 0;
        file->end = 0;
        while (file->end < STEPS && file->data[file->end]) file->end++;
        f->cutoff = f->retry_at = 0;
        f->outcome = RECOVERED;
        break;
    }
    }
    return false;
}

unsigned run(const Model *model, const Schedule *s, Trace *trace) {
    if (s->count > STEPS) return INVALID_SCHEDULE;
    File file = {0};
    Network net = {0};
    Clock clock = {0};
    Arena arena = {0};
    Frame f = {0};
    uint32_t random, actor;
    void *root[] = { &file, &net, &clock, &random, &arena, &actor };
    if (trace) trace->count = 0;
    for (unsigned i = 0; i < s->count; i++) {
        const Choice *step = &s->steps[i];
        actor = step->actor;
        random = step->value;
        if (!step->ticks || step->ticks > 4) return INVALID_SCHEDULE;
        clock.delta = step->ticks;
        file.fail = step->faults & IO_ERROR;
        net.drop = step->faults & DROP;
        arena.oom = step->faults & OOM;
        f.outcome = NO_WORK;
        perform(SELECT, root[model->select.slot], &f, model->inject_bug);
        if (f.actor < WRITER || f.actor > REBOOT) return INVALID_SCHEDULE;
        const Plan *turn = &model->turns[f.actor];
        for (size_t j = 0; j < turn->count; j++) {
            Instruction instr = turn->body[j];
            if (!perform(instr.op, root[instr.slot], &f, model->inject_bug)) break;
        }
        if (trace) trace->events[trace->count++] = (Event){
            clock.now, file.end, file.durable, net.acknowledged,
            f.cutoff, f.retry_at, f.outcome
        };
        /* Every prefix a client saw acknowledged must survive recovery. */
        if (f.outcome == RECOVERED && net.acknowledged > file.end) return LOST_PREFIX;
    }
    return HOLDS;
}

unsigned durability(const Schedule *s, void *context) {
    return run(context, s, NULL);
}
