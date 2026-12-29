#include "duplex.h"

/* A delivered frame commits both peers at once. Track the unacknowledged
   bytes in each direction rather than separate mirrored credit counters. */
struct channel {
    unsigned debt[2];
    unsigned finished;
    int reset;
    unsigned id;
};

enum frame { open_stream = 1, data, update, finish, reset };

static unsigned phase(const struct channel *c, unsigned side) {
    if (c->reset) return 4;
    if (c->finished == 3) return 5;
    if (!c->finished) return 1;
    return c->finished == (1u << side) ? 2 : 3;
}

static unsigned commit_frame(struct channel *c, unsigned src, enum frame frame, unsigned n) {
    if (c->reset || c->finished == 3) return 4;
    unsigned side = 1u << src;
    if (frame == update) {
        if (c->debt[1-src] < n) return 4;
        c->debt[1-src] -= n;
    } else if (frame == reset) {
        c->reset = 1;
    } else if (c->finished & side) {
        return 4;
    } else if (frame == finish) {
        c->finished |= side;
    } else if (frame == data) {
        if (c->debt[src]+n > 64) return 3;
        c->debt[src] += n;
    }
    return 0;
}

static uint64_t send_frame(uint64_t h, struct channel *c, unsigned seed,
                            unsigned src, enum frame frame, unsigned n) {
    unsigned status = commit_frame(c, src, frame, n);
    unsigned expected = frame == data ? n : 0;
    unsigned bytes = status ? 0 : 3+expected;
    h = fold(fold(h, status), bytes);
    if (!status) {
        unsigned cut = 1 + seed%(bytes-1);
        h = fold(fold(fold(h, cut), bytes-cut), frame);
        h = fold(fold(h, c->id), n);
        for (unsigned j = 0; j < expected; ++j) h = fold(h, (uint8_t)(seed + 13*j));
    }
    for (unsigned k = 0; k < 2; ++k) {
        unsigned i = src ^ k;
        h = fold(fold(fold(h, 64-c->debt[i]), 64-c->debt[1-i]), phase(c, i));
    }
    return h;
}

uint64_t drive_duplex(uint64_t h, unsigned seed, unsigned size, unsigned close) {
    struct channel c = {{0, 0}, 0, 0, close%2 ? 15 : 1};
    unsigned reverse = 65-size;
    h = send_frame(h, &c, seed, 0, open_stream, 0);
    h = send_frame(h, &c, seed, 0, data, size);
    h = send_frame(h, &c, seed, 1, data, reverse);
    h = send_frame(h, &c, seed, 0, data, size);
    h = send_frame(h, &c, seed, 1, update, size);
    h = send_frame(h, &c, seed, 0, update, reverse);
    unsigned first = close % 2, second = 1-first;
    h = send_frame(h, &c, seed, first, close >= 2 ? reset : finish, 0);
    h = send_frame(h, &c, seed, first, data, 1);
    h = send_frame(h, &c, seed, second, data, size);
    h = send_frame(h, &c, seed, first, update, size);
    h = send_frame(h, &c, seed, second, finish, 0);
    return send_frame(h, &c, seed, second, update, 1);
}
