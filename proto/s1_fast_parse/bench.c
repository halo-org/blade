#define _POSIX_C_SOURCE 200809L
#include "fast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define REQUIRE(c) do { if (!(c)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

static char *corpus(size_t *size) {
    /* One canonical S1 module with a family of parameterized scan kernels.
     * Vary the names, loop limits, masks and bounds, not whitespace. */
    char *s = malloc(MAX_SOURCE);
    REQUIRE(s);
    size_t used = sprintf(s, "(module Scan\n  (export count_hits_0)\n  (import)\n"
                            "  (meta target \"x86-64\")\n");
    for (unsigned i = 0; ; i++) {
        unsigned limit = 64 + (i*137 % 4096);
        int n = snprintf(s + used, MAX_SOURCE - used,
            "  (fn count_hits_%u (params (values (slice u32)) (threshold u32)) u64\n"
            "    (uses (read values))\n"
            "    (bounds (stack 64) (heap 0) (steps %u))\n"
            "    (spec\n"
            "      (requires (<= (len values) %u))\n"
            "      (ensures (<= result (len values))))\n"
            "    (proof\n"
            "      (by bounded_increment values threshold)\n"
            "      (show (<= result (len values))))\n"
            "    (body\n"
            "      (var matches u64 0)\n"
            "      (for index 0 (len values)\n"
            "        (invariant (<= matches index) (<= index (len values)))\n"
            "        (decreases (- (len values) index))\n"
            "        (body\n"
            "          (let current (%c (at values index) 0x%x))\n"
            "          (when (%s current threshold)\n"
            "            (body\n"
            "              (set! matches (+ matches 1))))))\n"
            "      (return matches)))\n", i, 16*limit+64, limit, "&|^"[i%3],
            i*2654435761u, i%2 ? "<=" : ">=");
        REQUIRE(n > 0);
        if (used + n + 2 >= MAX_SOURCE) break;
        used += n;
    }
    s[used++] = ')';
    s[used++] = '\n';
    *size = used;
    return s;
}

static uint64_t now(void) {
    struct timespec t;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static Arena arena(size_t capacity) {
    Arena a = {.capacity=capacity};
    a.origin = malloc(capacity * sizeof *a.origin);
    a.extent = malloc(capacity * sizeof *a.extent);
    REQUIRE(a.origin && a.extent);
    return a;
}

static void release(Arena a) {
    free(a.origin);
    free(a.extent);
}

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void) {
    enum { ROUNDS = 11 };
    Parse parse[] = {scalar, sse2, avx2};
    const char *name[] = {"scalar", "sse2", "avx2"};
    size_t bytes;
    char *data = corpus(&bytes);
    const uint8_t *s = (const uint8_t *)data;
    Arena ref = arena(bytes/2 + 1);
    if (!scalar(&ref, s, bytes)) {
        fprintf(stderr,"invalid corpus at byte %u\n", ref.cursor);
        return 1;
    }
    printf("bytes=%zu nodes=%u peak_depth=%u rounds=%d\n", bytes, ref.count, ref.peak_depth, ROUNDS);
    Arena out = arena(ref.count);
    for (unsigned k = 0; k < 3; k++) {
        memset(out.origin, k+1, out.capacity * sizeof *out.origin);
        memset(out.extent, k+1, out.capacity * sizeof *out.extent);
        uint64_t ns[ROUNDS];
        for (unsigned j = 0; j <= ROUNDS; j++) {
            uint64_t start = now();
            REQUIRE(parse[k](&out, s, bytes));
            if (j) ns[j-1] = now() - start;
        }
        REQUIRE(out.count == ref.count && out.peak_depth == ref.peak_depth && out.cursor == bytes);
        REQUIRE(!memcmp(out.origin, ref.origin, ref.count * sizeof *ref.origin));
        REQUIRE(!memcmp(out.extent, ref.extent, ref.count * sizeof *ref.extent));
        qsort(ns, ROUNDS, sizeof *ns, compare);
        printf("%s full_parse_mb_s=%.3f bytes_per_ast_node=%zu exact_parity=1\n", name[k],
               bytes * 1000.0 / ns[ROUNDS/2], sizeof *ref.origin + sizeof *ref.extent);
    }
    release(out);
    release(ref);
    free(data);
    return 0;
}
