#define _POSIX_C_SOURCE 200809L
#include "collections.h"
#include "wire.h"
#include "../timer.h"

static uint64_t churn(void) {
    const uint64_t step = UINT64_C(0x9e3779b97f4a7c15);
    struct tree t;
    tree_init(&t);
    uint64_t hash = 1;
    for (unsigned round = 0; round < 256; ++round) {
        for (unsigned i = 0; i < 128; ++i) {
            unsigned id = (i*61 + round) & 127;
            check(tree_insert(&t, (struct entry){id*step, id + round}), "tree insert");
        }
        for (unsigned i = 0; i < 256; ++i) {
            unsigned id = (i*173 + round) & 255;
            struct entry row;
            check(tree_find(&t, id*step, &row) == (id < 128), "tree lookup");
            hash = fold(hash, row.key ^ row.value);
        }
        for (unsigned i = 0; i < 128; ++i) {
            unsigned id = (i*43 + round) & 127;
            check(tree_remove(&t, id*step), "tree remove");
        }
        check(t.size == 0, "tree clear");
    }
    return hash;
}

static uint64_t ranges(void) {
    struct tree t;
    tree_init(&t);
    for (unsigned i = 0; i < 128; ++i) {
        unsigned id = i*29 & 127;
        check(tree_insert(&t, (struct entry){2*id + 1, i}), "range insert");
    }
    uint64_t hash = 1;
    for (unsigned q = 0; q < 32768; ++q) {
        unsigned lo = q*79 % 225;
        struct entry first, rows[16];
        check(tree_lower_bound(&t, lo, &first), "lower bound");
        size_t n = tree_range(&t, lo, lo + 31, rows, 16);
        check(n == 16 && first.key == rows[0].key, "range");
        hash = fold(hash, rows[q & 15].key*128 + rows[q & 15].value);
    }
    return hash;
}

static uint64_t singles(void) {
    uint8_t data[257];
    struct byte_ring ring = {data, sizeof data, 0, 0};
    uint64_t hash = 1;
    for (unsigned round = 0; round < 8192; ++round) {
        for (unsigned i = 0; i < 47; ++i) check(ring_push(&ring, round+i), "push");
        check(ring_peek(&ring, 46) == (uint8_t)(round+46), "peek");
        for (unsigned i = 0; i < 47; ++i) hash = fold(hash, ring_pop(&ring));
    }
    check(!ring.size, "empty byte ring");
    return hash;
}

static uint64_t blocks(void) {
    uint8_t data[509], in[127], out[127];
    struct byte_ring ring = {data, sizeof data, 0, 0};
    for (size_t i = 0; i < sizeof in; ++i) in[i] = 37*i;
    uint64_t hash = 1;
    for (size_t i = 0; i < 32768; ++i) {
        size_t index = i % sizeof in;
        in[index] = i;
        check(ring_write(&ring, in, sizeof in) && ring_read(&ring, out, sizeof out), "ring block");
        hash = fold(hash, out[index]*256u + out[0]);
    }
    return hash;
}

static uint64_t pages(void) {
    uint64_t mask = 0, hash = 1;
    for (unsigned i = 0; i < 64; ++i) check(slab_alloc(&mask) == i, "initial page");
    for (unsigned round = 0; round < 16384; ++round) {
        for (unsigned i = 0; i < 32; ++i) check(slab_free(&mask, (i*13 + round) & 63), "free page");
        for (unsigned i = 0; i < 32; ++i) hash = fold(hash, slab_alloc(&mask));
        check(slab_alloc(&mask) == 64, "full slab");
    }
    return hash;
}

static uint64_t ring_bytes(void) {
    uint8_t data[4093], in[1024], out[1024];
    struct byte_ring q = {data, sizeof data, 0, 0};
    for (size_t i = 0; i < sizeof in; ++i) in[i] = 37*i;
    uint64_t hash = 0;
    for (unsigned block = 0; block < 2048; ++block) {
        in[0] = block;
        check(ring_write(&q, in, sizeof in) && ring_read(&q, out, sizeof out), "ring transfer");
        for (size_t i = 0; i < sizeof out; ++i) hash = fold(hash, out[i]);
    }
    return hash;
}

static uint64_t alarms(int rotating) {
    struct timers q;
    timers_init(&q);
    uint64_t handles[64], hash = rotating ? 1 : 0;
    unsigned rounds = rotating ? 8192 : 1024, stride = rotating ? 17 : 19;
    for (unsigned r = 0; r < rounds; ++r) {
        for (unsigned i = 0; i < 64; ++i) {
            handles[i] = schedule(&q, (i*stride + r) & 31, r*64 + i);
            check(handles[i] != 0, "schedule");
        }
        for (unsigned i = 0; i < 16; ++i)
            check(cancel_timer(&q, handles[i*4 + (rotating ? r & 3 : 0)]), "cancel");
        for (unsigned i = 0; i < 48; ++i) {
            uint64_t tag;
            check(pop_due(&q, 31, &tag), "pop expired");
            hash = fold(hash, tag);
        }
        check(!q.size, "empty timer queue");
    }
    return hash;
}

static uint64_t timer_ops(void) { return alarms(0); }

/* suite.blade measures a median of five after an untimed pass, inside
   each process. Keep that distinct from the outer median of paired ratios. */
static void suite(const char *name, unsigned units, uint64_t (*run_case)(void), uint64_t expected) {
    uint64_t samples[5], hash = run_case();
    check(hash == expected, name);
    for (unsigned i = 0; i < 5; ++i) {
        uint64_t start = now_ns();
        hash = run_case();
        uint64_t end = now_ns();
        check(hash == expected && end > start, name);
        unsigned j = i;
        while (j && samples[j-1] > end - start) {
            samples[j] = samples[j-1];
            --j;
        }
        samples[j] = end - start;
    }
    emit_sample(name, units, samples[2], hash, expected);
}

static uint64_t uris(void) {
    const char *src = "https://user:pass@example.org:8443/api/v1/../v2/./catalog/"
                      "id%7E3/item_007.json?q=latest%20items&sort=desc#summary";
    struct uri uri;
    uint64_t hash = 1;
    for (size_t i = 0; i < 32768; ++i) {
        check(uri_path(src, &uri), "URI round trip");
        hash = fold(hash, uri.port + uri.decoded[i % uri.length]);
        hash = fold(hash, uri.encoded[i % uri.used]);
    }
    return hash;
}

void bench_collections(void) {
    uint64_t start = now_ns();
    measure("btree-ops", 256*512, start, churn(), 0x65b8c675f0fb2361);
    start = now_ns();
    measure("btree-ranges", 32768, start, ranges(), 0x56ad4aeb93f1fc70);
    start = now_ns();
    measure("ring-single-bytes", 8192*47, start, singles(), 0x66f5d0795166c001);
    start = now_ns();
    measure("ring-block-bytes", 32768*127, start, blocks(), 0xf9f5c02d265043c2);
    start = now_ns();
    measure("slab-ops", 64 + 16384*65, start, pages(), 0x6cfc4111c4598801);
    suite("ring-bytes", 2097152, ring_bytes, 0x412eb5bed8c00000);
    suite("timer-ops", 131072, timer_ops, 0x447330eda0e4000);
    start = now_ns();
    measure("uri", 32768, start, uris(), 0x83eb723168795e5f);
    start = now_ns();
    measure("timer", 8192*128, start, alarms(1), 0xdfebb86b22b40001);
}

static uint64_t json_docs(void) {
    static const uint8_t doc[] = "{\"id\":1701,\"ok\":true,\"name\":\"blade\","
        "\"values\":[1,-2.3e4,0,null],\"tags\":{\"env\":\"dev\",\"port\":8080}}";
    uint64_t hash = 0;
    for (unsigned i = 0; i < 8192; ++i)
        check(json_events(doc, sizeof doc - 1, &hash) == 22, "suite JSON");
    return hash;
}

static int compare_keys(const void *left, const void *right) {
    uint64_t a = *(const uint64_t *)left, b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

static uint64_t sort_keys(void) {
    uint64_t keys[1024], seed = 1, hash = 0;
    for (unsigned pass = 0; pass < 128; ++pass) {
        for (unsigned i = 0; i < 1024; ++i) keys[i] = random64(&seed);
        qsort(keys, 1024, sizeof *keys, compare_keys);
        for (unsigned i = 0; i < 1024; ++i) hash = fold(hash, keys[i]);
    }
    return hash;
}

struct event { uint32_t key, id; };

static int compare_records(const void *left, const void *right) {
    const struct event *a = left, *b = right;
    if (a->key != b->key) return a->key > b->key ? 1 : -1;
    return (a->id > b->id) - (a->id < b->id);
}

static uint64_t sort_records(void) {
    struct event rows[4096];
    uint64_t seed = 1, hash = 0;
    for (unsigned pass = 0; pass < 16; ++pass) {
        for (unsigned i = 0; i < 4096; ++i)
            rows[i] = (struct event){random64(&seed) & 4095, i};
        qsort(rows, 4096, sizeof *rows, compare_records);
        for (unsigned i = 0; i < 4096; ++i)
            hash = fold(hash, rows[i].key*4096 + rows[i].id);
    }
    return hash;
}

static uint64_t maps(void) {
    struct word_map m;
    uint64_t hash = 0, step = 2654435761;
    for (unsigned round = 0; round < 32; ++round) {
        memset(m.state, 0, sizeof m.state);
        for (unsigned i = 0; i < 3072; ++i) check(word_put(&m, i*step, i+round), "map put");
        for (unsigned i = 0; i < 1024; ++i) check(word_delete(&m, 3*i*step), "map remove");
        for (unsigned i = 0; i < 4096; ++i) {
            uint64_t value;
            hash = fold(hash, word_get(&m, i*step, &value) ? value + 1 : 0);
        }
    }
    return hash;
}

static uint64_t utf8_bytes(void) {
    static const uint8_t message[] = "Time: \xc2\xa3\xe2\x82\xac\xf0\x90\x8d\x88\n";
    uint8_t data[4096];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = message[i % (sizeof message - 1)];
    uint64_t hash = 0;
    for (unsigned i = 0; i < 256; ++i) {
        data[4095] = i;
        hash = fold(hash, scalar_count(data, sizeof data) != SIZE_MAX);
    }
    return hash;
}

static uint64_t pipeline(void) {
    uint32_t data[8192];
    for (unsigned i = 0; i < 8192; ++i) data[i] = (i*39119) & 8191;
    uint64_t total = 0;
    for (unsigned i = 0; i < 128; ++i) total = filter_sum(data, 8192, i*64, total);
    return total;
}

static uint64_t fifo(void) {
    struct word_ring q = {0};
    uint64_t hash = 0;
    for (unsigned r = 0; r < 16384; ++r) {
        for (unsigned i = 0; i < 48; ++i) check(word_push(&q, r*48+i), "queue push");
        for (unsigned i = 0; i < 48; ++i) {
            uint64_t value;
            check(word_pop(&q, &value), "queue pop");
            hash = fold(hash, value);
        }
    }
    return hash;
}

void bench_suite(void) {
    suite("json-docs", 8192, json_docs, 0x1c6338d5f3cdc000);
    suite("sort-u64-keys", 131072, sort_keys, 0xa3644e1de6ad72bf);
    suite("sort-by-records", 65536, sort_records, 0x3f82aaa07fcac42e);
    suite("map-ops", 262144, maps, 0x784d7e04b1f77800);
    suite("utf8-bytes", 1048576, utf8_bytes, 0xfb287528ad87af80);
    suite("seq-items", 1048576, pipeline, 0xfcf61800);
    suite("ring-ops", 1572864, fifo, 0x37c98f72a3500000);
}
