#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

Id workload(char *s);
static char source[SOURCE_LIMIT];
static Pipeline p;

typedef uint64_t Ns;
static Ns now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return (Ns)t.tv_sec * 1000000000 + t.tv_nsec;
}

enum { LEX, PARSE, RESOLVE, LOWER, DCE, TOTAL, STAGES, RUNS = 31 };
static Ns times[STAGES][RUNS];

static int compare(const void *a, const void *b) {
    return (*(const Ns *)a > *(const Ns *)b) - (*(const Ns *)a < *(const Ns *)b);
}

int main(int argc, char **argv) {
    Id bytes = workload(source);
    if (argc == 2 && !strcmp(argv[1], "--source"))
        return fwrite(source, 1, bytes, stdout) != bytes;
    if (argc != 1) return 2;
    Id lines = 0;
    for (Id i = 0; i < bytes; i++) lines += source[i] == '\n';
    if (lines != 100000) abort();
    Id before = 0;
    for (int i = 0; i < RUNS; i++) {
        Ns t[STAGES];
        t[0] = now();
        if (!lex(&p, source, bytes)) goto failed;
        t[1] = now();
        if (!parse(&p)) goto failed;
        t[2] = now();
        if (!resolve(&p)) goto failed;
        t[3] = now();
        lower(&p);
        before = p.mir.count;
        t[4] = now();
        dce(&p);
        t[5] = now();
        if (p.fn.count != 5000 || p.mir.count >= before) abort();
        for (int j = 0; j < TOTAL; j++) times[j][i] = t[j+1] - t[j];
        times[TOTAL][i] = t[5] - t[0];
    }
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) abort();
    printf("lines=%u bytes=%u functions=%u tokens=%u ast=%u mir=%u live=%u\n",
           lines, bytes, p.fn.count, p.tok.count, p.ast.count, before, p.mir.count);
    printf("bytes_per_ast_node=%zu bytes_per_mir_inst=%zu arena_bytes=%zu\n",
           sizeof p.ast / NODE_LIMIT, sizeof p.mir / NODE_LIMIT, sizeof p + sizeof source);
    printf("peak_rss_mb=%.3f first_100kloc_ms=%.3f runs=%d\n",
           usage.ru_maxrss * 1024.0 / 1e6, times[TOTAL][0] / 1e6, RUNS);
    const char *stages[] = {"lex", "parse", "resolve", "lower", "dce", "total_100kloc"};
    for (int j = 0; j < STAGES; j++) {
        qsort(times[j], RUNS, sizeof(Ns), compare);
        printf("%s_ms=%.3f%c", stages[j], times[j][RUNS/2] / 1e6, j == TOTAL ? '\n' : ' ');
    }
    return 0;
failed:
    fprintf(stderr, "error at byte %u: %s\n", p.error_offset, p.error);
    return 1;
}
