#define _POSIX_C_SOURCE 200809L
#include "collections.h"
#include "../timer.h"

static uint64_t tree(unsigned mode) {
    struct tree t;
    uint64_t h = 1;
    for (unsigned r = 0; r < 64; ++r) {
        tree_init(&t);
        for (unsigned i = 0; i < 128; ++i) {
            unsigned k = mode ? i : 127-i;
            check(tree_insert(&t, (struct entry){k, k+r}), "split");
        }
        for (unsigned i = 0; i < 128; ++i) {
            struct entry row;
            if (!mode) {
                check(tree_find(&t, 39*i % 128, &row), "descending insert");
                h = fold(h, row.value);
            } else {
                unsigned edge = i%2 ? 127-i/2 : i/2;
                unsigned k = mode == 1 ? edge : 73*i % 128;
                check(tree_remove(&t, k) && !tree_remove(&t, k), "delete once");
                if (mode == 2) check(tree_insert(&t, (struct entry){k+128, i+r}), "reuse");
                h = fold(h, tree_lower_bound(&t, k, &row) ? row.key + row.value : 0);
            }
        }
    }
    return h;
}

static uint64_t alarms(int ties) {
    struct timers q;
    timers_init(&q);
    uint64_t h = 1;
    for (unsigned r = 0; r < 128; ++r) {
        for (unsigned i = 0; i < 64; ++i)
            check(schedule(&q, ties ? 1+r : 64-i, i+64*r) != 0, "schedule");
        check(schedule(&q, 0, 0) == 0, "timer capacity");
        for (unsigned i = 0; i < 64; ++i) {
            uint64_t due = ties ? 1+r : 1+i, tag;
            check(q.size && q.events[q.order[0]].due == due, "next deadline");
            if (!ties) check(!pop_due(&q, due-1, &tag), "early pop");
            check(pop_due(&q, due, &tag) && tag == 64*r + (ties ? i : 63-i), "timer order");
            h = fold(h, tag);
        }
    }
    return h;
}

static uint64_t saturation(void) {
    struct word_ring q = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i) check(word_push(&q, i), "ring fill");
    for (unsigned i = 0; i < 32768; ++i) {
        uint64_t x = 0;
        check(!word_push(&q, i) && word_pop(&q, &x) && x == i, "saturated FIFO");
        check(word_push(&q, 64+i), "refill");
        h = fold(h, x);
    }
    return h;
}

static uint64_t partial(void) {
    uint8_t storage[127], input[128], out[128] = {0};
    struct byte_ring ring = {storage, sizeof storage, 0, 0};
    uint64_t h = 1;
    for (size_t i = 0; i < sizeof input; ++i) input[i] = i+5;
    for (size_t i = 0; i < 4096; ++i) {
        size_t split = i%128;
        check(ring_write(&ring, input, split), "first segment");
        check(ring_write(&ring, input, ring.cap - ring.size) && ring.size == 127, "fill");
        check(ring_read(&ring, out, ring.size) && !out[127], "short read");
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

static uint64_t rotate(void) {
    uint8_t storage[127], input[61] = {0}, out[61];
    struct byte_ring ring = {storage, sizeof storage, 0, 0};
    uint64_t h = 1;
    check(ring_write(&ring, input, 61), "prime");
    for (size_t i = 0; i < 8192; ++i) {
        input[i%61] = i;
        check(ring_write(&ring, input, 61) && ring_read(&ring, out, 61), "rotate");
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

static uint64_t holes(void) {
    uint64_t h = 1, mask = 0;
    for (unsigned i = 0; i < 64; ++i) check(slab_alloc(&mask) == i, "slab fill");
    for (unsigned i = 0; i < 16384; ++i) {
        unsigned page = 41*i % 64;
        check(slab_free(&mask, page) && !slab_free(&mask, page) && !slab_free(&mask, 64),
              "free once");
        h = fold(h, mask);
        check(slab_alloc(&mask) == page && slab_alloc(&mask) == 64, "reuse page");
    }
    return h;
}

static uint64_t full(void) {
    struct word_map m = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) check(word_put(&m, i, i), "map fill");
    for (unsigned i = 0; i < 256; ++i) {
        unsigned key = 173*i % 4096;
        uint64_t value;
        check(!word_put(&m, key+4096, i) && word_put(&m, key, i+8192), "map at capacity");
        check(word_get(&m, key, &value), "update");
        h = fold(h, value);
    }
    return h;
}

static uint64_t recycle(void) {
    struct word_map m = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i) check(word_put(&m, 4095+4096*i, i), "cluster");
    for (unsigned i = 0; i < 4096; ++i) {
        unsigned key = 4095 + 4096*i;
        uint64_t value;
        check(word_delete(&m, key) && word_put(&m, key+262144, i+64), "recycle slot");
        check(word_get(&m, key+4096, &value) && value == i+1, "neighbor");
        h = fold(h, value);
    }
    return h;
}

static uint64_t zipped(void) {
    uint32_t xs[512], ys[512];
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        xs[i] = 317*i;
        ys[i] = 499*i;
    }
    for (size_t i = 0; i < 1024; ++i) h = zip_sum(xs, ys, i%513, h);
    return h;
}

static uint64_t partition(void) {
    uint32_t xs[256];
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        for (unsigned j = 0; j < 256; ++j) xs[j] = 73*j % 256;
        size_t n = partition_below(xs, 256, i%257);
        check(n == i%257, "partition count");
        h = fold(h, n);
        for (unsigned j = 0; j < 256; ++j) h = fold(h, xs[j]);
    }
    return h;
}

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint64_t order(int reverse) {
    uint64_t xs[1024], h = 1;
    for (unsigned i = 0; i < 32; ++i) {
        for (unsigned j = 0; j < 1024; ++j) xs[j] = reverse ? i+1024-j : (13*j+i)%4;
        qsort(xs, 1024, sizeof *xs, compare);
        for (unsigned j = 0; j < 1024; ++j) h = fold(h, xs[j]);
    }
    return h;
}

void bench_pressure(void) {
    uint64_t start;
    start = now_ns();
    measure("btree-descending", 64, start, tree(0), 0x89328cb156216001);
    start = now_ns();
    measure("btree-edge-delete", 64, start, tree(1), 0x31d7309b78826101);
    start = now_ns();
    measure("btree-rebalance", 64, start, tree(2), 0x623c74adbb458181);
    start = now_ns();
    measure("timer-ties", 128, start, alarms(1), 0x9a3e34352d37a001);
    start = now_ns();
    measure("timer-cutoff", 128, start, alarms(0), 0x9c9c27a1ee294001);
    start = now_ns();
    measure("ring-saturation", 32768, start, saturation(), 0x909f90b03f788001);
    start = now_ns();
    measure("bytering-partial", 4096, start, partial(), 0x7216f1e42df8e801);
    start = now_ns();
    measure("bytering-rotate", 8192, start, rotate(), 0x74977e6cbd94073e);
    start = now_ns();
    measure("slab-double-free", 16384, start, holes(), 0xdb63c9b3e886aa01);
    start = now_ns();
    measure("map-saturated", 256, start, full(), 0xa97ad44e21b1701);
    start = now_ns();
    measure("map-recycle", 4096, start, recycle(), 0xdee3c40e1715d001);
    start = now_ns();
    measure("seq-zip", 1024, start, zipped(), 0x17e4482b233e8);
    start = now_ns();
    measure("seq-partition", 1024, start, partition(), 0xe6bde610a88f91fb);
    start = now_ns();
    measure("sort-reverse", 32, start, order(1), 0x58a9b5d6faf05001);
    start = now_ns();
    measure("sort-clusters", 32, start, order(0), 0xc72e8a3b724ec001);
}
