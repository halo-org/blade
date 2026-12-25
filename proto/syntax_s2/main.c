#define _POSIX_C_SOURCE 200809L
#include "syntax.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    const char *path;
    char *text;
    size_t size;
} Source;

static Source load(const char *path) {
    FILE *f = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    Source s = {path, NULL, 0};
    for (;;) {
        s.text = realloc(s.text, 2 * s.size + 4096);
        if (!s.text) abort();
        size_t n = fread(s.text + s.size, 1, s.size + 4096, f);
        if (!n) break;
        s.size += n;
    }
    if (ferror(f) || fclose(f)) { perror(path); exit(1); }
    return s;
}

static int equal(const Tree *a, const Tree *b) {
    if (a->count != b->count) return 0;
    for (size_t i = 0; i < a->count; ++i) {
        Node x = a->nodes[i], y = b->nodes[i];
        if (x.tag != y.tag || x.length != y.length) return 0;
        if (x.text && memcmp(x.text, y.text, x.length)) return 0;
    }
    return 1;
}

// No lexeme can include quotes, escapes, or controls.
static void dump(const Node *n) {
    static const char *names[] = {
        #include "names.inc"
    };
    printf("[\"%s\"", names[n->tag]);
    for (const Node *t = n + 1; t < n + n->length;) {
        putchar(',');
        if (t->text) {
            putchar('"');
            fwrite(t->text, 1, t->length, stdout);
            putchar('"');
            ++t;
        } else {
            dump(t);
            t += t->length;
        }
    }
    putchar(']');
}

static void signatures(Tree tree) {
    for (size_t i = 0; i < tree.count; ++i) {
        if (tree.nodes[i].tag != N_signature) continue;
        Tree part = {.nodes = tree.nodes + i};
        unsigned lines;
        char *s = format(&part, &lines);
        fputs(s, stdout);
        free(s);
    }
}

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return t.tv_sec + 1e-9 * t.tv_nsec;
}

int main(int argc, char **argv) {
    const char *mode = argc >= 3 ? argv[1] : "";
    int bench = !strcmp(mode, "--bench"), emit = !strcmp(mode, "--fmt");
    int ast = !strcmp(mode, "--ast");
    int spec = !strcmp(mode, "--spec");
    if (!bench && !emit && !ast && !spec && strcmp(mode, "--check")) {
        fprintf(stderr, "usage: %s --fmt|--check|--bench|--ast|--spec FILE... (- for stdin)\n", argv[0]);
        return 2;
    }
    Source *files = calloc(argc, sizeof(Source));
    if (!files) abort();
    Tree tree = {0}, copy = {0};
    size_t bytes = 0, tokens = 0, audit = 0;
    int status = 0;
    for (int i = 2; i < argc; ++i) {
        Source s = files[i] = load(argv[i]);
        if (!parse(&tree, s.text, s.size)) {
            fprintf(stderr, "%s:%zu: syntax error or parser limit\n", s.path, tree.error);
            status = 1;
            break;
        }
        unsigned lines, again;
        char *out = format(&tree, &lines);
        if (!parse(&copy, out, strlen(out)) || !equal(&tree, &copy)) abort();
        char *twice = format(&copy, &again);
        if (lines != again || strcmp(out, twice)) abort();
        if (spec) {
            signatures(tree);
        } else if (ast) {
            dump(tree.nodes);
            putchar('\n');
        } else if (emit) {
            if (fputs(out, stdout) == EOF) status = 1;
        } else if (s.size != strlen(out) || memcmp(out, s.text, s.size)) {
            fprintf(stderr, "%s: not canonical\n", s.path);
            status = 1;
        }
        bytes += s.size;
        tokens += tree.tokens;
        audit += lines;
        free(twice);
        free(out);
    }
    if (!status && bench) {
        double rates[7];
        printf("bytes %zu tokens %zu spec_audit_lines %zu\n", bytes, tokens, audit);
        for (int trial = 0; trial < 7; ++trial) {
            size_t rounds = 1 + 100000000 / bytes, nodes = 0;
            double start = now();
            for (size_t r = 0; r < rounds; ++r)
                for (int i = 2; i < argc; ++i) {
                    if (!parse(&tree, files[i].text, files[i].size)) abort();
                    nodes += tree.count;
                }
            double seconds = now() - start;
            double rate = rounds * bytes / 1e6 / seconds;
            printf("rounds %zu nodes %zu seconds %.6f sample %.3f\n", rounds, nodes, seconds, rate);
            int j = trial;
            for (; j && rate < rates[j - 1]; --j) rates[j] = rates[j - 1];
            rates[j] = rate;
        }
        printf("parse_mb_s %.3f\n", rates[3]);
    }
    for (int i = 2; i < argc; ++i) free(files[i].text);
    free(files);
    free(tree.nodes);
    free(copy.nodes);
    return status;
}
