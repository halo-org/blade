#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "async: failed %s\n", #test); exit(EXIT_FAILURE); \
} } while (0)

static uint64_t now_ns(void) {
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return t.tv_sec * UINT64_C(1000000000) + t.tv_nsec;
}

static uint64_t fold(uint64_t hash, uint64_t word) {
    return (hash ^ word) * UINT64_C(1099511628211);
}

struct request {
    enum { RECEIVE, LOOKUP, PUBLISH } stage;
    uint64_t saved;
};

static uint64_t resume_request(struct request *frame, uint64_t word) {
    switch (frame->stage) {
    case RECEIVE:
        frame->saved = word;
        frame->stage = LOOKUP;
        return word ^ (word >> 23);
    case LOOKUP:
        frame->saved += word;
        frame->stage = PUBLISH;
        return frame->saved * UINT64_C(0x9e3779b97f4a7c15);
    case PUBLISH:
        frame->stage = RECEIVE;
        return word ^ frame->saved;
    }
    abort();
}

static uint64_t pipeline(void) {
    struct request tasks[128] = {0};
    uint64_t mail[128];
    for (size_t i = 0; i < 128; ++i)
        mail[i] = (i + 1) * UINT64_C(0x9e3779b97f4a7d);

    // Resume half the slab per turn, staggering the three pipeline stages.
    // For fixed i, slot = (2*i + 1)*turn + i visits all 128 slots in 128 turns.
    for (size_t turn = 0; turn < 131072; ++turn) {
        size_t stride = 2 * turn + 1;
        for (size_t i = 0; i < 64; ++i) {
            size_t slot = (i * stride + turn) & 127;
            mail[slot] = resume_request(&tasks[slot], mail[slot ^ 1]);
        }
    }
    uint64_t hash = 1;
    for (size_t i = 0; i < 128; ++i) hash = fold(hash, mail[i]);
    return hash;
}

struct echo {
    bool waiting;
    uint64_t sent;
};

static uint64_t resume_echo(struct echo *frame, uint64_t word) {
    if (!frame->waiting) {
        frame->sent = word;
        frame->waiting = true;
        return 0;
    }
    CHECK(word == frame->sent);
    frame->waiting = false;
    return word * UINT64_C(1099511628211) | 1;
}

struct channel {
    int pair[2];
    struct echo frame;
    uint64_t packet[2];
    uint64_t remaining;
};

static void dispatch(struct channel *ch, bool client) {
    CHECK(ch->remaining > 0);
    int fd = ch->pair[client];
    CHECK(read(fd, ch->packet, sizeof ch->packet) == sizeof ch->packet);
    CHECK(ch->packet[0] == ch->remaining);
    uint64_t next = resume_echo(&ch->frame, ch->packet[0] ^ ch->packet[1]);
    CHECK((next != 0) == client);
    // A zero action echoes the frame in place. Only the client writes new data.
    if (next != 0) {
        ch->packet[0] = --ch->remaining;
        ch->packet[1] = next;
        if (!ch->remaining) return;
    }
    CHECK(write(fd, ch->packet, sizeof ch->packet) == sizeof ch->packet);
}

static uint64_t echo(void) {
    int ep = epoll_create1(EPOLL_CLOEXEC);
    CHECK(ep >= 0);
    struct channel tasks[33] = {0};
    // Reactor reserves token zero. Each slot has exactly one packet in flight.
    for (unsigned i = 1; i <= 32; ++i) {
        struct channel *ch = &tasks[i];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, ch->pair) == 0);
        for (unsigned end = 0; end < 2; ++end) {
            struct epoll_event event = {.events = EPOLLIN, .data.u64 = 2 * i + end};
            CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, ch->pair[end], &event) == 0);
        }
        ch->packet[0] = ch->remaining = 1024;
        ch->packet[1] = i;
        CHECK(write(ch->pair[1], ch->packet, sizeof ch->packet) == sizeof ch->packet);
    }
    struct epoll_event events[32];
    int count = 0, cursor = 0;
    for (size_t i = 0; i < 32 * 1024 * 2; ++i) {
        if (cursor == count) {
            count = epoll_wait(ep, events, 32, 1000);
            CHECK(count > 0 && count <= 32);
            cursor = 0;
        }
        CHECK(events[cursor].data.u64 <= UINT32_MAX);
        unsigned token = events[cursor].data.u32;
        unsigned slot = token >> 1;
        CHECK(slot > 0 && slot <= 32);
        CHECK(events[cursor].events == EPOLLIN);
        dispatch(&tasks[slot], token & 1);
        ++cursor;
    }
    CHECK(cursor == count);
    // Fold in slot order, independent of epoll batching and readiness order.
    uint64_t hash = 1;
    for (unsigned i = 1; i <= 32; ++i) {
        CHECK(tasks[i].remaining == 0);
        CHECK(close(tasks[i].pair[1]) == 0);
        CHECK(close(tasks[i].pair[0]) == 0);
        hash = fold(hash, tasks[i].packet[1]);
    }
    CHECK(close(ep) == 0);
    return hash;
}

int main(void) {
    uint64_t start = now_ns();
    uint64_t requests = pipeline();
    uint64_t middle = now_ns();
    uint64_t replies = echo();
    uint64_t end = now_ns();
    CHECK(start < middle && middle < end);
    CHECK(printf("%" PRIx64 " %" PRIu64 " %" PRIx64 " %" PRIu64 "\n",
                 requests, middle - start, replies, end - middle) > 0);
    return fflush(stdout) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
