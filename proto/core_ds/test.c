#define _DEFAULT_SOURCE
#include "core.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

enum { STEPS = 1000000 };
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static uint32_t next(uint32_t *seed) {
    uint32_t x = *seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *seed = x;
}

static void arena_edges(void) {
    Arena a;
    void *p = &a;
    CHECK(arena_fixed(&a, NULL, 1) == DS_INVALID);
    CHECK(arena_fixed(&a, NULL, 0) == DS_OK);
    CHECK(arena_alloc(&a, 1, 1, &p) == DS_OOM && p == &a);
    _Alignas(16) unsigned char bytes[32];
    CHECK(arena_fixed(&a, bytes + 1, 31) == DS_OK);
    CHECK(arena_alloc(&a, 0, 1, &p) == DS_INVALID);
    CHECK(arena_alloc(&a, 1, 0, &p) == DS_INVALID);
    CHECK(arena_alloc(&a, 1, 3, &p) == DS_INVALID);
    CHECK(arena_alloc(&a, SIZE_MAX, 16, &p) == DS_OOM);
    CHECK(arena_alloc(&a, 1, (size_t)1 << 63, &p) == DS_OOM);
    CHECK(arena_alloc(&a, 17, 16, &p) == DS_OOM && a.used == 0 && p == &a);
    CHECK(arena_alloc(&a, 16, 16, &p) == DS_OK && p == bytes + 16);
    CHECK(!arena_remaining(&a));
    CHECK(arena_alloc(&a, 1, 1, &p) == DS_OOM && p == bytes + 16);
    CHECK(arena_drop(&a) == DS_OK && !a.base && !a.capacity);
}

static void mapped_lifetime(void) {
    Arena a;
    CHECK(arena_map(&a, 0) == DS_INVALID);
    for (int i = 0; i < 128; ++i) {
        CHECK(arena_map(&a, 8193) == DS_OK && a.mapped);
        void *p = NULL;
        CHECK(arena_alloc(&a, 8193, 1, &p) == DS_OK && p == a.base);
        memset(p, 0xcc, 8193);
        CHECK(arena_drop(&a) == DS_OK && !a.mapped);
        /* Verify actual release, not just cleared bookkeeping. */
        unsigned char resident[3];
        CHECK(mincore(p, 8193, resident) == -1 && errno == ENOMEM);
    }
}

static void arena_model(void) {
    unsigned char storage[1026];
    storage[0] = storage[1025] = 0xab;
    Arena a;
    CHECK(arena_fixed(&a, &storage[1], 1024) == DS_OK);
    uint32_t seed = 1;
    size_t used = 0;
    for (int i = 0; i < STEPS; ++i) {
        size_t n = next(&seed) % 95 + 1, align = 1u << (next(&seed) % 7);
        size_t first = used;
        while (first < 1024 && (uintptr_t)(a.base + first) % align) ++first;
        void *out = NULL;
        Status status = arena_alloc(&a, n, align, &out);
        if (first + n <= 1024) {
            CHECK(status == DS_OK && out == a.base + first);
            memset(out, i, n);
            used = first + n;
        } else {
            CHECK(status == DS_OOM && !out && a.used == used);
            arena_reset(&a);
            used = 0;
        }
        CHECK(a.used == used && arena_remaining(&a) == 1024 - used);
        CHECK(storage[0] == 0xab && storage[1025] == 0xab);
    }
}

typedef struct { uint32_t left, right; } Node;

static void pool_model(void) {
    Pool p;
    Node nodes[128], model[128];
    uint32_t seed = 2, len = 0, id = 7;
    CHECK(pool_init(&p, nodes, sizeof nodes, 0, 1) == DS_INVALID);
    CHECK(pool_init(&p, nodes, sizeof nodes, sizeof(Node), 129) == DS_INVALID);
    CHECK(pool_init(&p, nodes, sizeof nodes, SIZE_MAX, 2) == DS_INVALID);
    CHECK(pool_init(&p, NULL, 0, sizeof(Node), 0) == DS_OK);
    CHECK(pool_push(&p, nodes, &id) == DS_OOM && id == 7);
    CHECK(pool_pop(&p) == DS_NOT_FOUND);
    CHECK(pool_init(&p, nodes, sizeof nodes, sizeof(Node), 128) == DS_OK);
    for (int i = 0; i < STEPS; ++i) {
        uint32_t r = next(&seed);
        if (r & 1) {
            Node n = {r, next(&seed)};
            id = UINT32_MAX;
            Status status = pool_push(&p, &n, &id);
            if (len == 128) {
                CHECK(status == DS_OOM && id == UINT32_MAX);
            } else {
                CHECK(status == DS_OK && id == len);
                model[len++] = n;
            }
        } else if (r & 2) {
            CHECK(pool_pop(&p) == (len ? DS_OK : DS_NOT_FOUND));
            if (len) --len;
        } else {
            uint32_t j = next(&seed) % 130;
            const Node *n = pool_get(&p, j);
            if (j < len) {
                CHECK(n == &nodes[j] && n->left == model[j].left && n->right == model[j].right);
            } else {
                CHECK(n == NULL);
            }
        }
        CHECK(p.len == len && !pool_get(&p, len) && !pool_get(&p, UINT32_MAX));
        if (!(i % 4096)) CHECK(!memcmp(nodes, model, len * sizeof(Node)));
    }
}

/* Independently check uniqueness, reachability and iterator completeness. */
static void map_invariant(const Map *m) {
    uint32_t cursor = 0, count = 0;
    for (uint32_t i = 0; i < m->capacity; ++i) {
        const Slot *s = &m->slots[i];
        CHECK(s->state == EMPTY || s->state == LIVE || s->state == DELETED);
        if (s->state != LIVE) continue;
        ++count;
        uint32_t home = map_home(m, s->key);
        uint32_t distance = (i + m->capacity - home) % m->capacity;
        CHECK(distance < MAP_PROBES);
        for (uint32_t j = 0; j < distance; ++j) {
            const Slot *prior = &m->slots[(home + j) % m->capacity];
            CHECK(prior->state == DELETED || (prior->state == LIVE && prior->key != s->key));
        }
        CHECK(map_next(m, &cursor) == s && cursor == i + 1);
    }
    CHECK(count == m->len && !map_next(m, &cursor) && cursor == m->capacity);
}

static void map_edges(void) {
    Map m;
    Slot slots[32];
    CHECK(map_init(&m, NULL, 32) == DS_INVALID);
    CHECK(map_init(&m, slots, 0) == DS_INVALID);
    CHECK(map_init(&m, slots, 31) == DS_INVALID);
    CHECK(map_init(&m, slots, 32) == DS_OK);
    for (uint32_t i = 0; i < 32; ++i) CHECK(map_put(&m, i, i) == DS_OK);
    CHECK(map_put(&m, UINT64_MAX, 0) == DS_OOM && m.len == 32);
    CHECK(map_put(&m, 0, UINT32_MAX) == DS_OK && m.len == 32);
    uint32_t value = 0;
    CHECK(map_get(&m, 0, &value) == DS_OK && value == UINT32_MAX);
    CHECK(map_remove(&m, 0) == DS_OK && map_remove(&m, 0) == DS_NOT_FOUND);
    CHECK(map_put(&m, UINT64_MAX, 0) == DS_OK && m.len == 32);
    map_invariant(&m);
}

static void map_model(void) {
    enum { N = 1024 };
    Map m, replay;
    Slot slots[2 * N], duplicate[2 * N];
    uint32_t values[N] = {0}, seed = 3, count = 0;
    bool live[N] = {false};
    CHECK(map_init(&m, slots, 2 * N) == DS_OK);
    CHECK(map_init(&replay, duplicate, 2 * N) == DS_OK);
    for (int i = 0; i < STEPS; ++i) {
        uint32_t k = next(&seed) % N, v = next(&seed), got = 0;
        uint64_t key = UINT64_MAX - k;
        switch (v % 3) {
        case 0:
            CHECK(map_put(&m, key, v) == DS_OK && map_put(&replay, key, v) == DS_OK);
            if (!live[k]) ++count;
            live[k] = true;
            values[k] = v;
            break;
        case 1:
            CHECK(map_remove(&m, key) == (live[k] ? DS_OK : DS_NOT_FOUND));
            CHECK(map_remove(&replay, key) == (live[k] ? DS_OK : DS_NOT_FOUND));
            if (live[k]) --count;
            live[k] = false;
            break;
        default:
            CHECK(map_get(&m, key, &got) == (live[k] ? DS_OK : DS_NOT_FOUND));
            CHECK(got == (live[k] ? values[k] : 0));
        }
        CHECK(m.len == count && replay.len == count);
        if (!(i % 4096)) {
            map_invariant(&m);
            uint32_t a = 0, b = 0;
            const Slot *s;
            while ((s = map_next(&m, &a))) {
                const Slot *t = map_next(&replay, &b);
                CHECK(t && a == b && s->key == t->key && s->value == t->value);
                uint64_t j = UINT64_MAX - s->key;
                CHECK(j < N && live[j] && s->value == values[j]);
            }
        }
    }
}

static void collision_storm(void) {
    Map m;
    Slot slots[128];
    uint64_t keys[MAP_PROBES + 1];
    CHECK(map_init(&m, slots, 128) == DS_OK);
    int n = 0;
    for (uint64_t k = 0; n <= MAP_PROBES; ++k) {
        if (map_home(&m, k) == 127) keys[n++] = k;
    }
    for (int i = 0; i < MAP_PROBES; ++i) CHECK(map_put(&m, keys[i], i) == DS_OK);
    for (int i = 0; i < STEPS; ++i) {
        CHECK(map_put(&m, keys[MAP_PROBES], i) == DS_PROBE_LIMIT);
    }
    CHECK(map_remove(&m, keys[0]) == DS_OK);
    CHECK(map_put(&m, keys[MAP_PROBES - 1], 42) == DS_OK && m.len == MAP_PROBES - 1);
    CHECK(map_put(&m, keys[MAP_PROBES], 99) == DS_OK && m.len == MAP_PROBES);
    uint32_t value;
    CHECK(map_get(&m, keys[MAP_PROBES - 1], &value) == DS_OK && value == 42);
    map_invariant(&m);

    /* The same probe failure must not consume a symbol or any arena space. */
    Interner t;
    Arena a;
    Symbol symbols[MAP_PROBES + 1];
    char storage[5 * (MAP_PROBES + 1)];
    CHECK(arena_fixed(&a, storage, sizeof storage) == DS_OK);
    CHECK(interner_init(&t, &a, slots, 128, symbols, MAP_PROBES + 1) == DS_OK);
    for (uint32_t i = 0; i <= MAP_PROBES; ++i) {
        char bytes[4];
        uint64_t k = keys[i];
        for (int j = 3; j >= 0; --j) {
            bytes[j] = k % 31;
            k /= 31;
        }
        CHECK(!k);
        uint32_t id = UINT32_MAX;
        Status status = intern(&t, bytes, 4, &id);
        if (i == MAP_PROBES) {
            CHECK(status == DS_PROBE_LIMIT && id == UINT32_MAX);
        } else {
            CHECK(status == DS_OK && id == i);
        }
    }
    CHECK(t.symbols.len == MAP_PROBES && t.heads.len == MAP_PROBES);
    CHECK(arena_remaining(&a) == 5);
}

static void interner_invariant(const Interner *t) {
    map_invariant(&t->heads);
    uint32_t cursor = 0, count = 0;
    const Slot *head;
    while ((head = map_next(&t->heads, &cursor))) {
        uint32_t id = head->value;
        CHECK(id < t->symbols.len);
        while (id != UINT32_MAX) {
            const Symbol *s = resolve(t, id);
            CHECK(s && (s->prev == UINT32_MAX || s->prev < id));
            size_t start = (uintptr_t)s->text - (uintptr_t)t->arena->base;
            CHECK(start < t->arena->used && s->len < t->arena->used - start);
            CHECK(s->text[s->len] == 0);
            uint64_t key = 0;
            for (uint32_t j = 0; j < s->len; ++j) key = key * 31 + (unsigned char)s->text[j];
            CHECK(key == head->key);
            ++count;
            id = s->prev;
        }
    }
    CHECK(count == t->symbols.len && !resolve(t, count));
}

static void interner_limits(void) {
    Arena a;
    Interner t;
    Slot slots[2];
    Symbol symbols[2];
    char buf[4];
    /* Exhaust each dimension independently; duplicates must still succeed. */
    for (int limit = 0; limit < 3; ++limit) {
        CHECK(arena_fixed(&a, buf, limit == 0 ? 2 : 4) == DS_OK);
        CHECK(interner_init(&t, &a, slots, limit == 1 ? 1 : 2,
                            symbols, limit == 2 ? 1 : 2) == DS_OK);
        uint32_t id = 77;
        CHECK(intern(&t, NULL, 1, &id) == DS_INVALID && id == 77);
        CHECK(intern(&t, "x", 1, &id) == DS_OK && id == 0);
        id = 77;
        CHECK(intern(&t, "y", 1, &id) == DS_OOM && id == 77);
        CHECK(intern(&t, "x", 1, &id) == DS_OK && id == 0);
        CHECK(a.used == 2 && t.symbols.len == 1 && t.heads.len == 1);
        interner_invariant(&t);
    }
    CHECK(arena_fixed(&a, buf, 4) == DS_OK);
    CHECK(interner_init(&t, &a, slots, 2, symbols, 2) == DS_OK);
    uint32_t id;
    CHECK(intern(&t, NULL, 0, &id) == DS_OK && id == 0);
    CHECK(intern(&t, "\0\0", 2, &id) == DS_OK && id == 1);
    CHECK(intern(&t, "", 0, &id) == DS_OK && id == 0 && !arena_remaining(&a));
    CHECK(t.heads.len == 1 && t.symbols.len == 2);
    interner_invariant(&t);
}

static void interner_collisions(void) {
    /* Each two-byte chunk, Aa or BB, has the same base-31 fingerprint. */
    char storage[256 * 17], word[16];
    Slot slot;
    Symbol symbols[256];
    Arena a;
    Interner t;
    CHECK(arena_fixed(&a, storage, sizeof storage) == DS_OK);
    CHECK(interner_init(&t, &a, &slot, 1, symbols, 256) == DS_OK);
    for (unsigned i = 0; i < 512; ++i) {
        for (int j = 0; j < 8; ++j) memcpy(word + j * 2, i & (1u << j) ? "Aa" : "BB", 2);
        uint32_t id;
        CHECK(intern(&t, word, 16, &id) == DS_OK && id == i % 256);
        CHECK(!memcmp(resolve(&t, id)->text, word, 16));
    }
    CHECK(t.heads.len == 1 && t.symbols.len == 256 && !arena_remaining(&a));
    interner_invariant(&t);
}

static void interner_model(void) {
    enum { N = 4096 };
    Arena a;
    Interner t;
    Slot slots[2 * N];
    Symbol symbols[N];
    uint32_t ids[N], seed = 4, count = 0;
    memset(ids, 0xff, sizeof ids);
    CHECK(arena_map(&a, N * 5) == DS_OK);
    CHECK(interner_init(&t, &a, slots, 2 * N, symbols, N) == DS_OK);
    for (int i = 0; i < STEPS; ++i) {
        uint32_t k = next(&seed) % N, id;
        char word[5];
        CHECK(snprintf(word, sizeof word, "%04x", k) == 4);
        CHECK(intern(&t, word, 4, &id) == DS_OK);
        if (ids[k] == UINT32_MAX) ids[k] = count++;
        CHECK(id == ids[k] && t.symbols.len == count && a.used == count * 5);
        const Symbol *s = resolve(&t, id);
        CHECK(s && s->text != word && s->len == 4 && !memcmp(s->text, word, 5));
    }
    CHECK(count == N && !arena_remaining(&a));
    interner_invariant(&t);
    CHECK(arena_drop(&a) == DS_OK);
}

int main(void) {
    void (*const tests[])(void) = {
        arena_edges, mapped_lifetime, arena_model, pool_model, map_edges,
        map_model, collision_storm, interner_limits, interner_collisions, interner_model
    };
    size_t passed = 0;
    for (size_t i = 0; i < sizeof tests / sizeof *tests; ++i) {
        tests[i]();
        ++passed;
    }
    printf("proptests_passed,%zu,groups\n", passed);
}
