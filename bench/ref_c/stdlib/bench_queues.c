#define _POSIX_C_SOURCE 200809L
#include "queues.h"
#include "../timer.h"

enum scenario { single, prime, clear, skip, huge, lookahead, saturate, absolute,
                delayed, churn, latest, cancel_full, intermittent };

static uint64_t buffers(enum scenario op) {
    uint8_t data[48], out[48];
    struct fifo q = {.capacity = op == single ? 1 : 37};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        for (unsigned j = 0; j < 48; ++j) data[j] = 113*i+5*j;
        h = fold(h, enqueue(&q, data, 19*i%49));
        if (op == clear && i%7 == 1) h = fold(h, discard(&q, NULL, UINT64_MAX));
        if (op == skip || op == huge) {
            uint64_t n = op == skip ? 7*i%43 : UINT64_MAX-i;
            h = fold(h, discard(&q, NULL, n));
        }
        if (op == lookahead) {
            h = fold(h, inspect(&q, q.count));
            h = fold(h, inspect(&q, (i*17)%38));
        }
        h = fold(h, enqueue(&q, data+47, 1));
        memset(out, 0xaa, sizeof out);
        size_t want = op == prime ? 23*i%49 : i%17;
        h = fold(h, discard(&q, out, want));
        for (unsigned j = 0; j < 48; ++j) h = fold(h, out[j]);
        h = fold(h, inspect(&q, 0));
        discard(&q, NULL, 1);
        h = fold(h, q.count);
    }
    return h;
}

static uint64_t clocks(enum scenario op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        uint64_t now = op == absolute ? i : UINT64_MAX-i;
        uint64_t step = 73*i%8193;
        h = fold(h, sat_add(now, step));
        h = fold(h, now);
        if (op == absolute) now = now < step ? step : now;
        else now = sat_add(now, op == delayed ? i/2 : step);
        h = fold(h, now);
        h = fold(h, sat_add(now, step));
    }
    return h;
}

static uint64_t alarms(enum scenario op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) {
        struct agenda a = {0};
        uint64_t tickets[64];
        for (unsigned j = 0; j < 64; ++j) {
            uint64_t due = (i+23*j)%37;
            if (op == latest) due = UINT64_MAX - due%5;
            tickets[j] = book(&a, due, 1000+j);
            check(tickets[j] != 0, "timer allocation");
        }
        h = fold(h, book(&a, 0, 0) == 0);
        if (op == churn || op == cancel_full) {
            for (unsigned j = 0; j < 32; ++j) {
                uint64_t t = tickets[(i+17*j)%64];
                h = fold(h, agenda_cancel(&a, t));
                if (op == churn) check(book(&a, i%37, j) != 0, "timer reuse");
                h = fold(h, agenda_cancel(&a, t));
            }
        }
        for (unsigned j = 0; j < 96; ++j) {
            uint64_t now = op == intermittent ? j/2 : UINT64_MAX;
            if (op == latest && j < 64) now -= 1;
            struct reminder next = agenda_first(&a), item = poll_due(&a, now);
            h = fold(fold(h, next.ticket != 0), next.deadline);
            h = fold(fold(h, item.ticket != 0), item.tag);
            h = fold(h, a.count);
        }
        check(!a.count, "alarms drained");
    }
    return h;
}

void bench_queues(void) {
    uint64_t start;
    start = now_ns();
    measure("queue-single", 4096, start, buffers(single), 0xf3021c0aacd2e72);
    start = now_ns();
    measure("queue-prime", 4096, start, buffers(prime), 0xe38f84b7dfacd4a);
    start = now_ns();
    measure("queue-clear", 4096, start, buffers(clear), 0x2e1d50fae4c4a449);
    start = now_ns();
    measure("queue-skip", 4096, start, buffers(skip), 0x22825c3ffa147640);
    start = now_ns();
    measure("queue-huge", 4096, start, buffers(huge), 0x3c0a236b8e456a1c);
    start = now_ns();
    measure("queue-lookahead", 4096, start, buffers(lookahead), 0xbee4a72336e19a3f);
    start = now_ns();
    measure("queue-saturate", 8192, start, clocks(saturate), 0x9df8f20bbe141d62);
    start = now_ns();
    measure("queue-absolute", 8192, start, clocks(absolute), 0x55134ff22c49f383);
    start = now_ns();
    measure("queue-delayed", 8192, start, clocks(delayed), 0x57efdba540936ced);
    start = now_ns();
    measure("queue-churn", 256, start, alarms(churn), 0x906d091a22d0af48);
    start = now_ns();
    measure("queue-latest", 256, start, alarms(latest), 0x964dd3ea517ce003);
    start = now_ns();
    measure("queue-cancel-full", 256, start, alarms(cancel_full), 0xea8b9ee6cfc75c8);
    start = now_ns();
    measure("queue-intermittent", 256, start, alarms(intermittent), 0x4c68d26eeee7daab);
}
