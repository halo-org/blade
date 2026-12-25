#include "wal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

/* For every effect, vary the callee's grant, the caller's declaration,
   and the forwarding edge independently. */
static void effects(void) {
    Plan plan;
    for (unsigned cap = DISK; cap <= SCHED; cap <<= 1) {
        unsigned other = cap == DISK ? NET : DISK;
        Function functions[] = {
            { cap, 1, { cap }, 1, {{ 0, 1, {0}, 0 }} },
            { cap, 2, { other, cap }, 1, {{ 1, 1, {1}, 0 }} }
        };
        Program p = { &cap, 1, functions, 2 };
        Function *caller = &functions[1];
        CHECK(lower(&p, caller->params, 2, &plan) == OK);
        CHECK(plan.count == 1 && plan.body[0].slot == 1);
        CHECK(lower(&p, (unsigned[]){ cap, cap }, 2, &plan) == WRONG_CAP);
        CHECK(!plan.count);
        caller->body[0].slot[0] = 0;
        CHECK(check(&p) == WRONG_CAP);
        caller->body[0].slot[0] = 2;
        CHECK(check(&p) == UNBOUND);
        caller->body[0].slot[0] = 1;
        caller->effects = 0;
        CHECK(check(&p) == UNDECLARED);
        caller->effects = cap;
        functions[0].effects = 0;
        CHECK(check(&p) == UNDECLARED);
        functions[0].arity = 0;
        functions[0].body[0].argc = 0;
        CHECK(check(&p) == ARITY); /* ambient primitive */
        functions[0].effects = cap;
        CHECK(check(&p) == BAD_SIGNATURE);
    }
    Function pure[] = { {0}, {0} };
    pure[1].count = 1; /* pure calls pure */
    Program p = { NULL, 0, pure, 2 };
    CHECK(lower(&p, NULL, 0, &plan) == OK && plan.count == 0);
    pure[1].body[0].actor = WRITER;
    CHECK(check(&p) == NO_SCHEDULER);
    pure[1].body[0] = (Call){ .target = 1 };
    CHECK(check(&p) == BAD_TARGET);
    pure[1].body[0].target = 99;
    CHECK(check(&p) == BAD_TARGET);
    Function tree[5] = {0};
    for (unsigned i = 1; i < 5; i++) {
        tree[i].count = MAX_CALLS;
        for (unsigned j = 0; j < MAX_CALLS; j++) tree[i].body[j].target = i - 1;
    }
    p = (Program){ NULL, 0, tree, 5 };
    CHECK(lower(&p, NULL, 0, &plan) == TOO_LARGE && !plan.count);
}

/* One reduced witness for this finding, not a fixture per random seed. */
static const Schedule lost_prefix = { 6, {
    { WRITER, 1, 0, 0 }, { FLUSHER, 1, 0, 0 }, { WRITER, 1, 0, 0 },
    { FLUSHER, 1, IO_ERROR, 0 }, { FLUSHER, 2, 0, 0 }, { REBOOT, 1, 0, 0 }
} };

static void regression(Model *buggy, Model *fixed) {
    uint64_t seed;
    Schedule s;
    CHECK(discover(durability, buggy, 4096, &seed, &s));
    CHECK(seed == 4);
    shrink(durability, buggy, &s);
    CHECK(s.count == lost_prefix.count);
    CHECK(!memcmp(s.steps, lost_prefix.steps, s.count * sizeof(Choice)));
    CHECK(durability(&s, buggy) == LOST_PREFIX && durability(&s, fixed) == HOLDS);
    for (unsigned i = 0; i < s.count; i++) {
        Schedule t = s;
        --t.count;
        memmove(t.steps + i, t.steps + i + 1, (t.count - i) * sizeof(Choice));
        CHECK(durability(&t, buggy) == HOLDS);
        if (s.steps[i].faults) {
            t = s;
            t.steps[i].faults = 0;
            CHECK(durability(&t, buggy) == HOLDS);
        }
        if (s.steps[i].ticks > 1) {
            t = s;
            --t.steps[i].ticks;
            CHECK(durability(&t, buggy) == HOLDS);
        }
    }
}

static void corpus(Model *buggy, Model *fixed) {
    enum { SEEDS = 4096 };
    unsigned coverage = 0, failures = 0;
    for (uint64_t k = 0; k < SEEDS; k++) {
        uint64_t seed = k == SEEDS - 1 ? UINT64_MAX : k;
        Schedule s, replay;
        Trace a, b;
        generate(seed, &s);
        CHECK(run(fixed, &s, &a) == HOLDS && a.count == STEPS);
        for (unsigned i = 0; i < a.count; i++) {
            const Event *e = &a.events[i];
            coverage |= 1u << e->outcome;
            CHECK(e->now == (i ? a.events[i - 1].now : 0) + s.steps[i].ticks);
            CHECK(e->acknowledged <= e->durable && e->durable <= e->end);
        }
        unsigned finding = run(buggy, &s, &a);
        generate(seed, &replay);
        CHECK(run(buggy, &replay, &b) == finding);
        CHECK(!memcmp(s.steps, replay.steps, sizeof s.steps));
        CHECK(a.count == b.count && !memcmp(a.events, b.events, a.count * sizeof(Event)));
        failures += finding == LOST_PREFIX;
    }
    CHECK(coverage == (1u << OUTCOMES) - 1 && failures > 0);
    printf("seeds=%u outcomes=%u buggy_losses=%u fixed_losses=0 replay_mismatches=0\n",
           SEEDS, OUTCOMES, failures);
}

int main(void) {
    Model buggy, fixed;
    effects();
    CHECK(init(&buggy, true) == OK && init(&fixed, false) == OK);
    regression(&buggy, &fixed);
    corpus(&buggy, &fixed);
    return 0;
}
