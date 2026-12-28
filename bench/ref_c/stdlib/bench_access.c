#define _POSIX_C_SOURCE 200809L
#include "collections.h"
#include "../timer.h"

static uint64_t population(void) {
    uint64_t h = 1, words[64] = {0};
    for (size_t i = 0; i < 8192; ++i) {
        words[i & 63] = i*UINT64_C(0x9e3779b97f4a7c15);
        h = fold(h, cardinality(words, 64));
    }
    return h;
}

static uint64_t vacancy(void) {
    uint64_t h = 1, words[64];
    memset(words, 0xff, sizeof words);
    for (size_t i = 0; i < 8192; ++i) {
        size_t bit = i*311 % 4096;
        uint64_t mask = UINT64_C(1) << (bit % 64);
        words[bit/64] &= ~mask;
        h = fold(h, first_free(words, 64));
        words[bit/64] |= mask;
    }
    check(first_free(words, 64) == 4096, "full bitmap");
    return h;
}

static uint64_t clustered(void) {
    struct word_map table = {0};
    uint64_t h = 1;
    for (size_t i = 0; i < 128; ++i) check(word_put(&table, i*4096, 73+i), "map insert");
    for (size_t i = 0; i < 64; ++i) check(word_delete(&table, i*8192), "map remove");
    for (size_t i = 0; i < 8192; ++i) {
        uint64_t key = (i*61) & 255, value;
        int found = word_get(&table, key*4096, &value);
        check(found == (key < 128 && (key & 1)), "map tombstone");
        h = fold(h, found ? value : 0);
    }
    return h;
}

static uint64_t replace_full(void) {
    struct tree t;
    tree_init(&t);
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        check(tree_insert(&t, (struct entry){i, i}), "tree fill");
    for (unsigned i = 0; i < 8192; ++i) {
        unsigned key = (i*53) & 127;
        struct entry row;
        check(tree_insert(&t, (struct entry){key, 128+i}), "tree update");
        check(!tree_insert(&t, (struct entry){128, i}), "tree full");
        check(tree_find(&t, key, &row), "tree find");
        h = fold(h, row.value);
    }
    return h;
}

static uint64_t wrapped(void) {
    uint8_t storage[257];
    struct byte_ring q = {storage, sizeof storage, 0, 0};
    uint64_t h = 1;
    for (size_t i = 0; i < sizeof storage; ++i) check(ring_push(&q, i), "ring fill");
    for (unsigned i = 0; i < 32768; ++i) {
        check(ring_pop(&q) >= 0 && ring_push(&q, i*17), "ring shift");
        int v = ring_peek(&q, i*71 % 260);
        h = fold(h, v < 0 ? 256 : v);
    }
    return h;
}

static uint64_t stale(void) {
    struct timers q;
    timers_init(&q);
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        uint64_t old = schedule(&q, 17, i), tag;
        check(cancel_timer(&q, old), "cancel timer");
        uint64_t current = schedule(&q, 17, i+1);
        check(current && current != old && !cancel_timer(&q, old), "stale timer");
        check(pop_due(&q, 17, &tag), "replacement timer");
        h = fold(h, tag);
    }
    return h;
}

static uint64_t duplicates(void) {
    uint64_t h = 1, keys[1024], high = UINT64_C(1) << 63;
    for (size_t i = 0; i < 1024; ++i) keys[i] = high + 2*(i/5);
    for (size_t i = 0; i < 32768; ++i)
        h = fold(h, first_equal(keys, 1024, high + (i*257 % 512)));
    return h;
}

static uint64_t unique(void) {
    uint64_t h = 1;
    uint32_t values[256];
    for (unsigned i = 0; i < 2048; ++i) {
        unsigned size = 1 + (i & 15);
        for (unsigned j = 0; j < 256; ++j) values[j] = j/size;
        size_t n = dedup(values, 256);
        check(n == 1 + 255/size, "dedup count");
        h = fold(h, n + values[i % n]);
    }
    return h;
}

static uint64_t scan(void) {
    uint8_t buf[257];
    memset(buf, 'a', sizeof buf);
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        size_t pos = i*29 % sizeof buf;
        buf[pos] = 'b';
        h = fold(h, find_slice(buf, sizeof buf, "aaaaaaab"));
        buf[pos] = 'a';
    }
    return h;
}

static uint64_t trim(void) {
    uint8_t buf[257];
    for (size_t i = 0; i < sizeof buf; ++i) buf[i] = 9 + i % 5;
    uint64_t h = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        size_t pos = i*29 % sizeof buf, off;
        buf[pos] = 'A';
        check(trim_span(buf, sizeof buf, &off) == 1, "trim length");
        h = fold(h, sizeof buf - off + buf[off]);
        buf[pos] = ' ';
    }
    return h;
}

static uint64_t rate_limit(void) {
    struct bucket accounts[2] = {0};
    char input[7];
    uint8_t reply[4];
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        unsigned phase = i % 32;
        const char *s = phase == 0 ? "=3north" : phase == 1 ? "?south" :
                        phase == 16 ? "=1south" : phase % 2 ? "+south" : "+north";
        size_t n = strlen(s);
        check(n <= sizeof input, "quota input");
        memcpy(input, s, n);
        check(quota(accounts, i*UINT64_C(125000000), input, n, reply), "quota decision");
        for (size_t j = 0; j < sizeof reply; ++j) h = fold(h, reply[j]);
    }
    return h;
}

void bench_access(void) {
    uint64_t start = now_ns();
    measure("bitmap-population", 8192, start, population(), 0x4c793c5529d9b5ac);
    start = now_ns();
    measure("bitmap-vacancy", 8192, start, vacancy(), 0xd88a7a10fb9b6001);
    start = now_ns();
    measure("map-tombstones", 8192, start, clustered(), 0x387918c1fe16001);
    start = now_ns();
    measure("btree-full-update", 8192, start, replace_full(), 0x8bf1fb4fe666e001);
    start = now_ns();
    measure("ring-wrapped-peek", 32768, start, wrapped(), 0xf2fe60c11882f7c);
    start = now_ns();
    measure("timer-stale-cancel", 16384, start, stale(), 0x1c69aa35a1774001);
    start = now_ns();
    measure("search-duplicates", 32768, start, duplicates(), 0x4f9d1878f4b61801);
    start = now_ns();
    measure("seq-dedup", 2048, start, unique(), 0xf55b5c3102de5ddf);
    start = now_ns();
    measure("bytes-find", 2048, start, scan(), 0x6ef391d40ebbb6d9);
    start = now_ns();
    measure("bytes-trim", 8192, start, trim(), 0x6dbd24de56649886);
    start = now_ns();
    measure("quota-decisions", 8192, start, rate_limit(), 0x13f6dfc19f0e3b1d);
}
