#define _POSIX_C_SOURCE 200809L
#include "examples.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint8_t image[65536];
static Layout out;
static Module modules[3];

static int64_t ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return t.tv_sec * INT64_C(1000000000) + t.tv_nsec;
}

static void link_all(void) {
    enum LinkError err = link_elf(modules,3,image,sizeof(image),&out);
    if (err) { fprintf(stderr,"link error %d\n",err); exit(1); }
}

int main(void) {
    example(modules,true);
    link_all();
    run("build/example.elf",image,out.size);
    printf("output_elf_bytes=%zu native_exec_pass=1 symbols=%zu/%zu live\n",
           out.size,out.live,out.count);
    printf("dce_bytes_eliminated_pct=%.6f (%zu/%zu payload bytes; %zu BSS bytes separately)\n",
           100.0*out.dead_bytes/out.input_bytes,(size_t)out.dead_bytes,
           (size_t)out.input_bytes,(size_t)out.dead_bss);
    thousand(modules);
    link_all();
    if (out.live != 1000) return 1;
    run("build/chain.elf",image,out.size);
    enum { RUNS = 2000 };
    int64_t t0 = ns();
    for (int i = 0; i < RUNS; ++i) link_all();
    int64_t elapsed = ns()-t0;
    printf("link_us_1000_syms=%.6f (mean of %d warm in-memory links, 999 relocs)\n",
           elapsed/(1000.0*RUNS),RUNS);
    return 0;
}
