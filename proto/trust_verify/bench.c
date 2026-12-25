#define _POSIX_C_SOURCE 200809L
#include "trust.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static Trust t;
static uint8_t file[MAX_ELF], bundle[MAX_BUNDLE], manifest[MAX_SIDE];
static Slice load(const char *name, uint8_t *p, size_t max) {
    FILE *f = fopen(name,"rb");
    if (!f) exit(1);
    size_t n = fread(p,1,max,f);
    if (!n || !feof(f) || ferror(f) || fclose(f)) exit(1);
    return (Slice){p,n};
}
static double now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) exit(1);
    return ts.tv_sec + ts.tv_nsec*1e-9;
}
int main(int argc, char **argv) {
    if (argc != 4) return 1;
    Slice elf = load(argv[1],file,sizeof file);
    Slice side = load(argv[2],manifest,sizeof manifest);
    Slice tree = load(argv[3],bundle,sizeof bundle);
    Digest root = sha_bytes(side.p,side.n);
    double trials[21];
    for (int i = 0; i < 21; ++i) {
        double start = now();
        if (verify(&t,elf,tree,side,&root) || t.covered-t.axiom_bytes != 1048576) return 1;
        double elapsed = (now()-start)*1e6;
        int j = i;
        while (j && trials[j-1] > elapsed) { trials[j]=trials[j-1]; --j; }
        trials[j] = elapsed;
    }
    printf("rx_bytes=%u verified_bytes=%u proof_bytes=%zu manifest_bytes=%zu median_us=%.3f verify_us_per_mb=%.3f\n",
           t.covered,t.covered-t.axiom_bytes,tree.n,t.size,trials[10],trials[10]*1000000/t.covered);
    return 0;
}
