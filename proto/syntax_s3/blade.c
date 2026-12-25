#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include "parser.h"
#include "format.h"

static Source load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    if (fseek(f, 0, SEEK_END)) { perror(path); exit(2); }
    long bytes = ftell(f);
    if (bytes < 0 || bytes > UINT32_MAX) exit(2);
    rewind(f);
    Source src = {.bytes = bytes, .text = grow(NULL, bytes+1)};
    if (fread(src.text, 1, bytes, f) != (size_t)bytes) { perror(path); exit(2); }
    fclose(f);
    return src;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + 1e-9*t.tv_nsec;
}

static void bench(Source *sources, int n) {
    size_t tokens = 0, bytes = 0, nodes = 0;
    for (int i = 0; i < n; i++) {
        tokens += sources[i].tokens;
        bytes += sources[i].bytes;
        nodes += sources[i].used;
    }
    printf("tokens %zu bytes %zu\n", tokens, bytes);
    size_t runs = 1 + 50000000/bytes;
    printf("rounds %zu nodes %zu\n", runs, nodes*runs);
    for (int sample = 0; sample < 7; sample++) {
        double start = now();
        for (size_t r = 0; r < runs; r++)
            for (int i = 0; i < n; i++)
                if (!parse(&sources[i])) exit(1);
        printf("parse_mb_s %.3f\n", bytes*runs/1e6/(now()-start));
    }
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: s3 --parse|--tree|--fmt|--spec|--check|--bench file ...\n");
        return 2;
    }
    const char *mode = argv[1];
    Source *sources = calloc(argc-2, sizeof *sources);
    if (!sources) return 2;
    int rc = 0;
    for (int i = 0; i < argc-2; ++i) {
        Source *src = &sources[i];
        *src = load(argv[i+2]);
        if (!parse(src)) { rc = 1; break; }
        if (!strcmp(mode, "--tree")) {
            for (size_t j = 0; j < src->used; ++j) {
                Node a = src->tree[j];
                printf("%u %u %u\n", a.tag, a.pos, a.size);
            }
        } else if (!strcmp(mode, "--fmt")) {
            format(stdout, src);
        } else if (!strcmp(mode, "--spec")) {
            audit(stdout, src);
        } else if (!strcmp(mode, "--check")) {
            char *buf;
            size_t len;
            FILE *out = open_memstream(&buf, &len);
            if (!out) return 2;
            format(out, src);
            if (fclose(out)) return 2;
            if (len != src->bytes || memcmp(buf, src->text, len)) rc = 1;
            free(buf);
        } else if (strcmp(mode, "--bench") && strcmp(mode, "--parse")) {
            rc = 2;
            break;
        }
    }
    if (!rc && !strcmp(mode, "--bench")) bench(sources, argc-2);
    for (int i = 0; i < argc-2; ++i) {
        free(sources[i].text);
        free(sources[i].tree);
        free(sources[i].stack);
    }
    free(sources);
    return rc;
}
