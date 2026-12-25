#ifndef WAL_H
#define WAL_H

#include "effects.h"
#include "sim.h"

enum Outcome {
    NO_WORK, APPENDED, REQUEST_LOST, OUT_OF_MEMORY, APPEND_ERROR,
    BEGIN_SYNC, BACKOFF, SYNC_ERROR, REPLY_LOST, ACK, RECOVERED, OUTCOMES
};
enum Finding { HOLDS, LOST_PREFIX, INVALID_SCHEDULE };

typedef struct {
    uint32_t now, end, durable, acknowledged, cutoff, retry_at, outcome;
} Event;

typedef struct { unsigned count; Event events[STEPS]; } Trace;
typedef struct {
    Instruction select;
    Plan turns[REBOOT + 1];
    bool inject_bug;
} Model;

enum Error init(Model *model, bool inject_bug);
unsigned run(const Model *model, const Schedule *s, Trace *trace);
unsigned durability(const Schedule *s, void *context);

#endif
