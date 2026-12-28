#define _POSIX_C_SOURCE 200809L
#include "state.h"
#include "../timer.h"

static void transfer(struct node *a, struct node *b) {
    struct message reply = receive(b, request(a, b->id));
    check(reply.ok, "replica rejected request");
    receive(a, reply);
}

static uint64_t split(struct node *a, struct node *b, struct node *c) {
    check(timeout_node(a) && timeout_node(b), "concurrent candidates");
    struct message late = request(b, 3);
    transfer(a, c);
    c->role = follower;
    memset(c->matched, 0, sizeof c->matched);
    struct message reply = receive(c, late);
    check(!reply.ok, "one vote per term");
    receive(b, reply);
    check(a->role == leader && b->role == candidate && c->vote == a->id, "split vote");
    return 10*a->id + b->id;
}

static uint64_t delayed(struct node *a, struct node *b, uint64_t input) {
    check(timeout_node(a), "first term");
    struct message grant = receive(b, request(a, 2));
    check(grant.ok && timeout_node(a), "second term");
    receive(a, grant);
    check(!propose(a, input), "delayed vote");
    transfer(a, b);
    check(propose(a, input), "proposal");
    struct message first = request(a, 2);
    struct message ack = receive(b, first);
    transfer(a, b);
    check(propose(a, input+1), "next proposal");
    transfer(a, b);
    receive(a, ack);
    receive(a, receive(b, first));
    check(a->commit == 2 && request(a, 2).index == 2 && b->log[1].value == input+1,
          "reordered acknowledgments");
    return b->log[1].value + b->log[1].term;
}

static uint64_t catch_up(struct node *a, struct node *b, struct node *c, uint64_t input) {
    check(timeout_node(a), "election");
    transfer(a, b);
    for (unsigned j = 0; j < 16; ++j) {
        check(propose(a, input+j), "primary");
        transfer(a, b);
    }
    uint64_t h = 1;
    for (unsigned j = 0; j < 16; ++j) {
        transfer(a, c);
        check(c->commit == j+1 && c->log[j].value == input+j, "commit prefix");
        h = fold(h, c->log[j].value);
    }
    return h;
}

static uint64_t conflict(struct node *a, struct node *b, struct node *c,
                         uint64_t input, unsigned mode) {
    check(timeout_node(a), "election");
    transfer(a, b);
    check(propose(a, input), "initial commit");
    transfer(a, b);
    transfer(a, b);
    if (mode == 3) {
        for (unsigned j = 0; j < 8; ++j) check(propose(a, input+j), "uncommitted suffix");
        check(timeout_node(b), "replacement election");
        transfer(b, c);
        check(propose(b, input+9), "replacement entry");
        transfer(b, a);
        transfer(b, a);
        transfer(b, a);
        check(a->used == 2 && a->commit == 2 && a->role == follower &&
              a->log[0].value == input && a->log[1].term == 2 && a->log[1].value == input+9,
              "truncate uncommitted suffix");
        return fold(a->log[0].value, a->log[1].value);
    }
    struct message msg = {.command=append_entry, .from=3, .to=2, .term=2, .commit=1,
                          .entry={2, input+1}};
    if (mode == 4) {
        check(timeout_node(c) && timeout_node(c), "candidate with empty log");
        msg = request(c, 2);
    }
    struct message reply = receive(b, msg);
    check(!reply.ok && b->term == 2 && b->commit == 1 && b->log[0].value == input,
          "preserve committed prefix");
    return b->log[0].value + reply.command;
}

static uint64_t rounds(unsigned mode) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        struct node a = {.id=1}, b = {.id=2}, c = {.id=3};
        uint64_t result;
        switch (mode) {
        case 0: result = i&1 ? split(&b, &a, &c) : split(&a, &b, &c); break;
        case 1: result = delayed(&a, &b, i); break;
        case 2: result = catch_up(&a, &b, &c, i); break;
        default: result = conflict(&a, &b, &c, i, mode); break;
        }
        h = fold(h, result);
    }
    return h;
}

void bench_elections(void) {
    uint64_t start;
    start = now_ns();
    measure("raft-split-vote", 1024, start, rounds(0), 0xfe6df34b33ca1001);
    start = now_ns();
    measure("raft-delay", 1024, start, rounds(1), 0xeaa14f56dbf6dc01);
    start = now_ns();
    measure("raft-catch-up", 1024, start, rounds(2), 0xd6eba1ca77f4a401);
    start = now_ns();
    measure("raft-truncation", 1024, start, rounds(3), 0x440586b42747d401);
    start = now_ns();
    measure("raft-stale-log", 1024, start, rounds(4), 0xbc77a18f2a9f4801);
    start = now_ns();
    measure("raft-committed", 1024, start, rounds(5), 0xd84f332138661401);
}
