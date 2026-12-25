#define _POSIX_C_SOURCE 200809L
#include "compiler.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

int main(int argc, char **argv) {
    static const char *names[] = {"quicksort","byte_scan","simd_dot","sha256"};
    static const unsigned sizes[] = {1000000,64u<<20,100000000,64u<<20};
    if (argc < 3 || argc > 5) {
        fputs("usage: release WORKLOAD ELF [COUNT [128|256]]\n", stderr);
        return 2;
    }
    int w = 0;
    while (w < WORKLOADS && strcmp(names[w],argv[1])) ++w;
    if (w == WORKLOADS) return 2;
    unsigned n = sizes[w];
    if (argc >= 4) {
        char *end;
        unsigned long value = strtoul(argv[3],&end,10);
        if (*end || !value || value > INT32_MAX) return 2;
        n = value;
    }
    if (argc == 5 && strcmp(argv[4],"128") && strcmp(argv[4],"256")) return 2;
    bool avx2 = argc < 5 || !strcmp(argv[4],"256");
    Code g;
    uint8_t buf[MAX_CODE];
    if (!release(program(w,n),avx2,&g,buf)) return 1;
    FILE *out = fopen(argv[2],"wb");
    if (!out || fwrite(buf,1,g.x.n,out) != g.x.n || fclose(out) || chmod(argv[2],0755)) return 1;
    return 0;
}
