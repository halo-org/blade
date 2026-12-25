/* Benchmark the exact released code in-process. No process startup, argument
   parsing, or dynamic linking in either timed region. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "../../bench/ref_c/timer.h"

typedef uint64_t (*Kernel)(uint64_t, uint64_t *, uint64_t);
static uint64_t fib(uint64_t n, uint64_t *cells, uint64_t extra) {
    if (n < 2) return n;
    return fib(n-1, cells, extra) + fib(n-2, cells, extra);
}

static uint64_t elapsed(Kernel volatile run) {
    uint64_t t = now_ns(), total = 0;
    for (int i = 0; i < 4096; i++)
        for (int n = 0; n < 12; n++) total += run(n, NULL, 0);
    uint64_t ns = now_ns() - t;
    if (total != 4096 * 232) abort();
    return ns;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    int fd = open(argv[1], O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd, &st)) return 1;
    long entry = strtol(argv[2], NULL, 10);
    if (entry < 120 || entry >= st.st_size) return 1;
    uint8_t *code = mmap(NULL, st.st_size, PROT_READ|PROT_EXEC, MAP_PRIVATE, fd, 0);
    if (code == MAP_FAILED) return 1;
    Kernel blade = (Kernel)(code + entry);
    uint64_t b[9], g[9];
    elapsed(blade);
    elapsed(fib);
    for (int i = 0; i < 9; i++) {
        if (i % 2) g[i] = elapsed(fib);
        b[i] = elapsed(blade);
        if (!(i % 2)) g[i] = elapsed(fib);
    }
    printf("%f %f\n", median_ms(b, 9), median_ms(g, 9));
}
