#include "effects.h"

static int capability(unsigned kind) {
    return kind && kind <= SCHED && !(kind & (kind - 1));
}

enum Error check(const Program *p) {
    for (size_t i = 0; i < p->hosts; i++)
        if (!capability(p->requires[i])) return BAD_SIGNATURE;
    for (size_t i = 0; i < p->count; i++) {
        const Function *fn = &p->functions[i];
        if (fn->arity > MAX_ARGS || fn->count > MAX_CALLS) return TOO_LARGE;
        unsigned available = 0;
        for (unsigned k = 0; k < fn->arity; k++) {
            unsigned kind = fn->params[k];
            if (!capability(kind)) return BAD_SIGNATURE;
            available |= kind;
        }
        if (fn->effects & ~available) return BAD_SIGNATURE;
        int selected = 0;
        for (unsigned j = 0; j < fn->count; j++) {
            const Call *call = &fn->body[j];
            unsigned id = call->target;
            if (call->actor && (i + 1 != p->count || !selected))
                return NO_SCHEDULER;
            const unsigned *params;
            unsigned arity, effects;
            if (id < p->hosts) {
                params = &p->requires[id];
                arity = 1;
                effects = *params;
                if (effects == SCHED) selected = 1;
            } else {
                if (id - p->hosts >= i) return BAD_TARGET;
                const Function *callee = &p->functions[id - p->hosts];
                params = callee->params;
                arity = callee->arity;
                effects = callee->effects;
            }
            if (call->argc != arity) return ARITY;
            if (effects & ~fn->effects) return UNDECLARED;
            for (unsigned k = 0; k < arity; k++) {
                if (call->slot[k] >= fn->arity) return UNBOUND;
                if (fn->params[call->slot[k]] != params[k]) return WRONG_CAP;
            }
        }
    }
    return OK;
}

/* Collapse forwarding chains to root slot indices once, outside the hot loop.
   Count even empty calls against the expansion budget. */
static enum Error expand(const Program *p, const Function *fn, const unsigned *slots,
                         unsigned actor, unsigned *budget, Plan *plan) {
    for (unsigned i = 0; i < fn->count; i++) {
        if (!*budget) return TOO_LARGE;
        --*budget;
        const Call *call = &fn->body[i];
        unsigned guard = call->actor ? call->actor : actor;
        if (call->target < p->hosts) {
            plan->body[plan->count++] = (Instruction){
                call->target, slots[call->slot[0]], guard
            };
        } else {
            const Function *callee = &p->functions[call->target - p->hosts];
            unsigned args[MAX_ARGS];
            for (unsigned j = 0; j < call->argc; j++) args[j] = slots[call->slot[j]];
            enum Error err = expand(p, callee, args, guard, budget, plan);
            if (err) return err;
        }
    }
    return OK;
}

enum Error lower(const Program *p, const unsigned *root, size_t argc, Plan *out) {
    out->count = 0;
    enum Error err = check(p);
    if (err) return err;
    if (!p->count) return BAD_TARGET;
    const Function *entry = &p->functions[p->count - 1];
    if (argc != entry->arity) return ARITY;
    unsigned slots[MAX_ARGS];
    for (size_t i = 0; i < argc; i++) {
        if (entry->params[i] != root[i]) return WRONG_CAP;
        slots[i] = i;
    }
    unsigned budget = MAX_OPS;
    err = expand(p, entry, slots, 0, &budget, out);
    if (err) out->count = 0;
    return err;
}
