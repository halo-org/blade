#define _POSIX_C_SOURCE 200809L
#include "manifest.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static Image img;
static Manifest manifest;
static uint8_t file[MAX_FILE];
static double now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) exit(1);
    return ts.tv_sec + ts.tv_nsec*1e-9;
}
int main(int argc, char **argv) {
    enum { RUNS=31, BATCH=100 };
    FILE *f = argc == 2 ? fopen(argv[1],"rb") : NULL;
    if (!f) return 1;
    size_t n = fread(file,1,sizeof file,f);
    if (!n || ferror(f) || !feof(f) || fclose(f)) return 1;
    Policy policy = {.secret=1<<DI};
    double trials[RUNS];
    for (int i = 0; i < RUNS; ++i) {
        double start = now();
        for (int j = 0; j < BATCH; ++j) {
            if (!parse(&img,file,n)) return 1;
            Proof out = verify(&img,&policy);
            if (out.peak != 24 || !record(&manifest,&img,&policy,out)) return 1;
        }
        double elapsed = (now()-start)*1e6/BATCH;
        int j = i;
        while (j && elapsed < trials[j-1]) { trials[j]=trials[j-1]; --j; }
        trials[j] = elapsed;
    }
    unsigned rx = manifest.checked+manifest.assumed;
    printf("file_bytes=%zu rx_bytes=%u manifest_bytes=%u median_us=%.3f audit_us_per_kb=%.6f\n",
           n,rx,manifest.used,trials[RUNS/2],trials[RUNS/2]*1024/rx);
    return 0;
}
