#define _POSIX_C_SOURCE 200809L
#include "journals.h"
#include "../timer.h"

enum journal_case { no_room, overwrite, recycle, pair, oversize, terminal, wrap,
                    exact, frame, short_input, version, checksum_byte, altered };

static uint64_t observe(uint64_t h, int ok, const struct log_event *e) {
    h = fold(fold(fold(h, ok), e->seq), e->tick);
    h = fold(fold(fold(h, e->actor), e->kind), e->size);
    for (unsigned j = 0; j < 32; ++j) h = fold(h, e->payload[j]);
    return h;
}

static uint64_t roundtrip(uint64_t h, enum journal_case op, unsigned i, const uint8_t *data) {
    struct journal q = {.capacity=64, .first=i, .next=i};
    check(journal_push(&q, i+17, UINT32_MAX-i, UINT64_MAX-i, data, i%33), "trace frame");
    unsigned n = q.used;
    if (op == short_input && i%3) n -= 1+i%32;
    if (op == version && i%4) {
        q.data[31] = 2;
        uint64_t sum = fnv1a64(q.data+8, n-8);
        for (unsigned j = 0; j < 8; ++j) q.data[j] = sum>>(8*j);
    }
    if (op == checksum_byte && i%5) q.data[i%8] ^= 1;
    if (op == altered && i%7) q.data[n-1] ^= 1;
    struct log_event e = {.kind=777, .payload={204}};
    int ok = journal_decode(q.data, n, &e);
    return observe(h, ok, &e);
}

static uint64_t journals(enum journal_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        uint8_t data[34];
        for (unsigned j = 0; j < sizeof data; ++j) data[j] = 71*i+j;
        if (op >= frame) {
            h = roundtrip(h, op, i, data);
            continue;
        }
        uint64_t first = op == terminal ? UINT64_MAX-i%5 : UINT64_C(0xffffffff)+i;
        struct journal q = {.capacity=128, .first=first, .next=first};
        q.overwrite = op == overwrite || op == pair || op == wrap;
        if (op <= overwrite) q.capacity = 64+i%17;
        if (op == recycle) q.capacity = 91+i%13;
        if (op == pair) q.capacity = 64;
        if (op == wrap) q.capacity = 129;
        struct log_event e = {0};
        for (unsigned j = 0; j < 6; ++j) {
            unsigned n = (i+19*j)%33;
            if (op == pair) n = j%3 == 2 ? 32 : 0;
            if (op == oversize) n = 30+(i+j)%5;
            if (op == exact) n = 32;
            int ok = journal_push(&q, 400+i, UINT32_MAX-j, UINT64_MAX-i-j, data, n);
            h = fold(h, ok);
            if ((op == recycle && j%2) || (op == wrap && j%3 == 1) || op == terminal) {
                ok = journal_pop(&q, &e);
                h = observe(h, ok, &e);
            }
            h = fold(fold(fold(h, q.head), q.used), q.first);
            h = fold(fold(h, q.next), fnv1a64(q.data, q.used));
        }
        for (unsigned j = 0; j < 5; ++j) {
            int ok = journal_pop(&q, &e);
            h = observe(h, ok, &e);
        }
    }
    return h;
}

void bench_journals(void) {
    uint64_t start;
    start = now_ns();
    measure("journal-reject", 1024, start, journals(no_room), 0xc5aa82e31bb80cc4);
    start = now_ns();
    measure("journal-overwrite", 1024, start, journals(overwrite), 0xb91dfced77c721e8);
    start = now_ns();
    measure("journal-reuse", 1024, start, journals(recycle), 0x855b64af4723261d);
    start = now_ns();
    measure("journal-two-evictions", 1024, start, journals(pair), 0xfb6b07334d44df2d);
    start = now_ns();
    measure("journal-payload-limit", 1024, start, journals(oversize), 0x6fed178b9f196bff);
    start = now_ns();
    measure("journal-terminal", 1024, start, journals(terminal), 0x47a541b3b26de78c);
    start = now_ns();
    measure("journal-wrap", 1024, start, journals(wrap), 0x5f0c16d16107a153);
    start = now_ns();
    measure("journal-exact-fit", 1024, start, journals(exact), 0x7efb4a36c08556f);
    start = now_ns();
    measure("journal-decode", 1024, start, journals(frame), 0x89e57b3aa4a57351);
    start = now_ns();
    measure("journal-short", 1024, start, journals(short_input), 0xb1556e3d038fd398);
    start = now_ns();
    measure("journal-version", 1024, start, journals(version), 0xb417eadc7cd91671);
    start = now_ns();
    measure("journal-checksum", 1024, start, journals(checksum_byte), 0x6d2b1bae7a10c77b);
    start = now_ns();
    measure("journal-altered", 1024, start, journals(altered), 0x3a82e74dcdf02369);
}
