#define _POSIX_C_SOURCE 200809L
#include "elab.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint64_t now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) exit(1);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

int main(void) {
    char script[8192];
    Proof proof;
    Stats stats[64];
    size_t n = fread(script,1,sizeof script,stdin);
    if (n == sizeof script || ferror(stdin) || theorem_count > 64) return 1;
    script[n] = 0;
    if (!elaborate(script,&proof,stats) || !verify(proof.data,proof.n)) return 1;
    unsigned tokens = 0;
    puts("theorem tokens kernel_steps/cert_bytes");
    for (size_t i = 0; i < theorem_count; i++) {
        printf("%s %u %u\n",names[i],stats[i].tokens,stats[i].bytes);
        tokens += stats[i].tokens;
    }
    enum { SAMPLES = 21, REPEATS = 500 };
    uint64_t samples[SAMPLES];
    for (int i = 0; i < SAMPLES; ++i) {
        uint64_t start_ns = now();
        for (int r = 0; r < REPEATS; ++r)
            if (!elaborate(script,&proof,NULL) || !verify(proof.data,proof.n)) return 1;
        uint64_t elapsed = now() - start_ns;
        int j = i;
        while (j && samples[j-1] > elapsed) { samples[j] = samples[j-1]; --j; }
        samples[j] = elapsed;
    }
    double us = (double)samples[SAMPLES/2] / REPEATS / 1000;
    printf("theorems_verified=%zu script_tokens=%u raw_steps=%zu steps_per_token=%.6f\n",
           theorem_count,tokens,proof.n,(double)proof.n/tokens);
    printf("avg_script_tokens=%.6f avg_cert_bytes=%.6f\n",
           (double)tokens/theorem_count,(double)proof.n/theorem_count);
    printf("elab_plus_check_us=%.6f per_theorem_us=%.6f\n",us,us/theorem_count);
    return 0;
}
