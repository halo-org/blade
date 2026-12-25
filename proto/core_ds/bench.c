#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { OPS = 1000000, WORDS = 100000, SLOTS = 1 << 18, SAMPLES = 7 };
static Arena arena;
static Slot slots[SLOTS];
static Symbol symbols[WORDS];
static char names[WORDS][10];
static uint32_t ids[OPS], queries[OPS];
static uint64_t expected_ids, expected_lookup;

static void require(bool ok) {
    if (!ok) {
        fputs("benchmark failed setup or verification\n", stderr);
        exit(1);
    }
}

static void prepare(void) {
    uint32_t seed = 1;
    for (unsigned i = 0; i < WORDS; ++i) {
        require(snprintf(names[i], sizeof names[i], "sym_%05u", i) == 9);
    }
    for (unsigned i = 0; i < OPS; ++i) {
        seed = seed * 1664525u + 1013904223u;
        /* Intern: 10% new, 90% repeats. Lookup: 80% hits, 20% misses. */
        ids[i] = i < WORDS ? i : seed % WORDS;
        queries[i] = seed % WORDS + (i % 5 == 0 ? WORDS : 0);
        expected_ids += ids[i];
        if (queries[i] < WORDS) expected_lookup += queries[i] + 1;
    }
}

static uint64_t now(void) {
    struct timespec t;
    require(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static uint64_t allocations(void) {
    arena_reset(&arena);
    void *p = NULL;
    unsigned errors = 0;
    uint64_t start = now();
    for (unsigned i = 0; i < OPS; ++i) {
        errors |= arena_alloc(&arena, i % 32 + 1, 8, &p);
    }
    uint64_t elapsed = now() - start;
    require(!errors && arena.used == 20 * OPS && p == arena.base + arena.used - 32);
    return elapsed;
}

static uint64_t lookups(void) {
    Map m;
    require(map_init(&m, slots, SLOTS) == DS_OK);
    for (unsigned i = 0; i < WORDS; ++i) require(map_put(&m, i, i + 1) == DS_OK);
    uint64_t sum = 0;
    unsigned hits = 0;
    uint64_t start = now();
    for (unsigned i = 0; i < OPS; ++i) {
        uint32_t v = 0;
        hits += map_get(&m, queries[i], &v) == DS_OK;
        sum += v;
    }
    uint64_t elapsed = now() - start;
    require(sum == expected_lookup && hits == 4 * OPS / 5);
    return elapsed;
}

static uint64_t interning(void) {
    arena_reset(&arena);
    Interner t;
    require(interner_init(&t, &arena, slots, SLOTS, symbols, WORDS) == DS_OK);
    uint64_t sum = 0;
    unsigned errors = 0;
    uint64_t start = now();
    for (unsigned i = 0; i < OPS; ++i) {
        uint32_t id = 0;
        errors |= intern(&t, names[ids[i]], 9, &id);
        sum += id;
    }
    uint64_t elapsed = now() - start;
    require(!errors && sum == expected_ids && t.symbols.len == WORDS && arena.used == 10 * WORDS);
    return elapsed;
}

static void measure(const char *name, uint64_t (*run)(void)) {
    uint64_t times[SAMPLES];
    run(); /* warmup */
    for (unsigned i = 0; i < SAMPLES; ++i) {
        uint64_t ns = run();
        require(ns > 0);
        unsigned j = i;
        while (j && times[j - 1] > ns) {
            times[j] = times[j - 1];
            --j;
        }
        times[j] = ns;
    }
    printf("%s,%.6f,Mops/s\n", name, OPS * 1000.0 / times[SAMPLES / 2]);
}

int main(void) {
    prepare();
    require(arena_map(&arena, 20 * OPS) == DS_OK);
    measure("arena_alloc_mops_s", allocations);
    measure("hashmap_lookup_mops_s", lookups);
    measure("intern_mops_s", interning);
    require(arena_drop(&arena) == DS_OK);
}
