#define _POSIX_C_SOURCE 200809L
#include "s1.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    const char *path;
    char *src;
    size_t bytes;
    Tree tree;
} Sample;

static bool load(Sample *s, const char *path) {
    s->path = path;
    FILE *f = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, f))) {
        char *src = s->bytes + n > S1_MAX_BYTES ? NULL : realloc(s->src, s->bytes + n);
        if (!src) {
            ok = false;
            break;
        }
        s->src = src;
        memcpy(s->src + s->bytes, buf, n);
        s->bytes += n;
    }
    if (ferror(f)) ok = false;
    if (f != stdin && fclose(f)) ok = false;
    return ok;
}

static bool equal_ast(const Tree *a, const Tree *b) {
    if (a->count != b->count) return false;
    for (uint32_t i = 0; i < a->count; ++i) {
        const Node *x = a->nodes + i, *y = b->nodes + i;
        if (x->len != y->len || x->rule != y->rule || x->end != y->end
            || x->flat != y->flat || memcmp(a->src + x->pos, b->src + y->pos, x->len))
            return false;
    }
    return true;
}

static char *render(const Tree *t, size_t *bytes) {
    char *src;
    FILE *stream = open_memstream(&src, bytes);
    if (!stream) return NULL;
    format(t, stream, false);
    if (fclose(stream)) return NULL;
    return src;
}

static bool verify(const Sample *sample, bool canonical) {
    Tree other = {0};
    size_t n, m;
    char *a = render(&sample->tree, &n), *b = NULL;
    bool pass = a && parse(&other, a, n) && equal_ast(&sample->tree, &other)
        && (b = render(&other, &m)) && n == m && !memcmp(a, b, n);
    if (!pass) fprintf(stderr, "%s: AST round trip or idempotence failed\n", sample->path);
    else if (canonical && (sample->bytes != n || memcmp(sample->src, a, n))) {
        fprintf(stderr, "%s: not canonical\n", sample->path);
        pass = false;
    }
    free(other.nodes);
    free(a);
    free(b);
    return pass;
}

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void benchmark(Sample *s, int count) {
    size_t bytes = 0, tokens = 0;
    for (int i = 0; i < count; ++i) {
        bytes += s[i].bytes;
        tokens += s[i].tree.tokens;
    }
    double rates[7];
    for (unsigned run = 0; run < 7; ++run) {
        double start = now(), dt;
        size_t rounds = 0;
        do {
            for (unsigned j = 0; j < 32; ++j)
                for (int i = 0; i < count; ++i)
                    if (!parse(&s[i].tree, s[i].src, s[i].bytes)) abort();
            rounds += 32;
            dt = now() - start;
        } while (dt < 0.2);
        double rate = bytes * (double)rounds / (dt * 1e6);
        unsigned i = run;
        while (i && rate < rates[i-1]) {
            rates[i] = rates[i-1];
            --i;
        }
        rates[i] = rate;
    }
    printf("total_chars_5_progs=%zu\ntotal_tokens_5_progs=%zu\nparse_mb_s=%.3f\n",
           bytes, tokens, rates[3]);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: s1 parse|core|fmt|check|audit|bench file ...\n");
        return 2;
    }
    if (!strcmp(argv[1], "--audit") || !strcmp(argv[1], "--core")) argv[1] += 2;
    bool fmt = !strcmp(argv[1], "fmt"), spec = !strcmp(argv[1], "audit") || !strcmp(argv[1], "spec");
    bool bench = !strcmp(argv[1], "bench"), check = !strcmp(argv[1], "check");
    bool core = !strcmp(argv[1], "core");
    if (!fmt && !spec && !bench && !check && !core && strcmp(argv[1], "parse")) return 2;
    int count = argc - 2;
    Sample *samples = calloc(count, sizeof(Sample));
    if (!samples) return 2;
    int status = 0;
    for (int i = 0; i < count; ++i) {
        Sample *s = samples + i;
        if (!load(s, argv[i + 2])) {
            fprintf(stderr, "%s: cannot read or too large\n", s->path);
            status = 2;
            break;
        }
        s->tree.core = core;
        if (!parse(&s->tree, s->src, s->bytes)) {
            fprintf(stderr, "%s:%u: invalid S1 syntax\n", s->path, s->tree.cursor);
            status = 1;
            break;
        }
        if ((check || bench || fmt) && !verify(s, check || bench)) {
            status = 1;
            break;
        }
        if (fmt || spec) format(&s->tree, stdout, spec);
    }
    if (bench && !status) benchmark(samples, count);
    for (int i = 0; i < count; ++i) {
        free(samples[i].tree.nodes);
        free(samples[i].src);
    }
    free(samples);
    if (fflush(stdout) || ferror(stdout)) status = 2;
    return status;
}
