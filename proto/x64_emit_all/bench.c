#define _POSIX_C_SOURCE 200809L
#include "examples.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint64_t ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (uint64_t)t.tv_sec*1000000000 + t.tv_nsec;
}

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void) {
    static uint8_t image[IMAGE_CAP];
    static XLayout layout;
    static const char *const names[] = {"echo", "file", "fib", "dot"};
    size_t min = IMAGE_CAP, bytes = 0;
    uint64_t payload = 0, dead = 0;
    for (int i = 0; i < N_EXAMPLES; ++i) {
        if (build(i,image,&layout)) return 1;
        printf("%s: ELF=%zu bytes live=%zu/%zu symbols\n",names[i],layout.size,layout.live,layout.count);
        if (layout.size < min) min = layout.size;
        bytes += layout.size;
        payload += layout.input_bytes;
        dead += layout.dead_bytes;
    }
    /* Include fresh encoding and link of every module, including the whole
       runtime. Count actual output bytes, not dead bytes or implicit BSS. */
    enum { BATCHES = 21, RUNS = 500 };
    uint64_t times[BATCHES];
    for (int j = 0; j < BATCHES; ++j) {
        size_t actual = 0;
        uint64_t start = ns();
        for (int r = 0; r < RUNS; ++r) {
            for (int i = 0; i < N_EXAMPLES; ++i) {
                if (build(i,image,&layout)) return 1;
                actual += layout.size;
            }
        }
        times[j] = ns()-start;
        if (actual != bytes*RUNS) return 1;
    }
    qsort(times,BATCHES,sizeof *times,compare);
    printf("min_multimod_elf_bytes=%zu\n",min);
    printf("dce_eliminated_pct=%.6f (%" PRIu64 "/%" PRIu64 " file payload)\n",100.0*dead/payload,dead,payload);
    printf("encode_link_mb_s=%.6f (%zu bytes/%" PRIu64 " ns median)\n",
           1000.0*bytes*RUNS/times[BATCHES/2],bytes*RUNS,times[BATCHES/2]);
}
