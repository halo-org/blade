#define _POSIX_C_SOURCE 200809L
#include "lex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); abort(); \
} } while (0)

static const Lexer lex[] = { scalar, swar, simd };
static const char *const names[] = { "scalar", "swar", "simd" };
static uint32_t cases;

static void compare(const Byte *s, uint32_t n) {
    Token *ref = malloc((n + 1) * sizeof(Token));
    Token *out = malloc((n + 1) * sizeof(Token));
    CHECK(ref && out);
    uint32_t total = scalar(s, n, ref);
    for (int k = 1; k < 3; ++k) {
        memset(out, 0xcc, (n + 1) * sizeof(Token));
        uint32_t got = lex[k](s, n, out);
        if (got != total || memcmp(ref, out, total * sizeof(Token))) {
            uint32_t i = 0;
            while (i < total && i < got && !memcmp(ref + i, out + i, sizeof(Token))) ++i;
            fprintf(stderr, "%s n=%u token %u, total %u vs %u\n", names[k], n, i, total, got);
            if (i < total) fprintf(stderr, "scalar: %u %u %u\n", ref[i].kind, ref[i].start_offset, ref[i].len);
            if (i < got) fprintf(stderr, "actual: %u %u %u\n", out[i].kind, out[i].start_offset, out[i].len);
            for (uint32_t j = 0; j < n && j < 128; ++j) fprintf(stderr, "%02x", s[j]);
            abort();
        }
        CHECK(out[got].start_offset == 0xccccccccu);
    }
    ++cases;
    free(out);
    free(ref);
}

static uint32_t next(uint32_t *seed) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static void tests(void) {
    static const Byte sample[] = "fn x1(42, 0xFa) @a \"\\\"β\" = 0x 123a _";
    static const Token expect[] = {
        {0,2,KEYWORD}, {3,2,IDENT}, {5,1,DELIM}, {6,2,NUMBER},
        {8,1,DELIM}, {10,4,HEX}, {14,1,DELIM}, {16,1,DELIM}, {17,1,IDENT},
        {19,6,STRING}, {26,1,OP}, {28,2,ERROR}, {31,4,ERROR}, {36,1,IDENT}
    };
    Token tmp[sizeof sample];
    for (int k = 0; k < 3; ++k) {
        CHECK(lex[k](sample, sizeof sample - 1, tmp) == sizeof expect / sizeof *expect);
        CHECK(!memcmp(tmp, expect, sizeof expect));
    }
    static const char *const edge[] = {
        "", "\t\r\v\f\n", "mod requires ensures ensures_x 0XbA 8a 0xfG",
        "\"β日本語 🚀\"abc", "\"\\\"\\\\\"\"\"", "\"no close\\", "\"",
        "@ct(foo)fn offset_9(a:u64)->u64{a+0x7f}", "\\\"a b\"", "\"\\\\\\\\\\\\\\\"x\"",
        "abcdefghijklmno_123456789_abcdefghijklmnopqrstuvwxyz \"end\"",
        "\"abcdefghijklmnopqrstuvwxyz\\\"0123456789\\\\\" last", "//not_a_comment"
    };
    for (size_t i = 0; i < sizeof edge / sizeof *edge; ++i) {
        for (unsigned pad = 0; pad < 64; ++pad) {
            uint32_t len = (uint32_t)strlen(edge[i]);
            unsigned align = pad % 32;
            Byte *raw = malloc(align + pad + len + 1);
            CHECK(raw);
            Byte *p = raw + align;
            memset(p, ' ', pad);
            memcpy(p + pad, edge[i], len);
            for (unsigned j = 0; j <= len; ++j) compare(p, pad + j);
            free(raw);
        }
    }
    // Isolate every byte value in each position of a full SIMD block.
    Byte lanes[65];
    for (unsigned i = 0; i < 64; ++i) {
        memset(lanes, 'z', sizeof lanes);
        for (unsigned c = 0; c < 256; ++c) {
            lanes[i] = (Byte)c;
            compare(lanes, sizeof lanes);
        }
    }
    uint32_t seed = 91715;
    static const Byte alphabet[] = "0123XYZabc_ +\r\n\t@{[:!]}\\\\\\\"\"\"";
    for (unsigned i = 0; i < 10000; ++i) {
        uint32_t n = 1 + next(&seed) % 256;
        Byte *p = malloc(n);
        CHECK(p);
        for (uint32_t j = 0; j < n; ++j) {
            uint32_t x = next(&seed);
            p[j] = (i & 1) ? (Byte)x : alphabet[x % sizeof alphabet];
        }
        compare(p, n);
        free(p);
    }
    Byte *big = malloc(131073);
    CHECK(big);
    memset(big, '_', 131073);
    compare(big, 131073);
    memset(big, ' ', 131073);
    compare(big, 131073);
    big[0] = big[131072] = '"';
    compare(big, 131073);
    free(big);
    fprintf(stderr, "PASS: golden stream and %u differential cases\n", cases);
}

enum { BYTES = 16000000, TRIALS = 7 };

// Generated functions exercise contracts, indexing, loops, attributes,
// data-dependent names, hexadecimal masks and UTF-8 string metadata.
static void corpus(Byte *dst) {
    static const char *const field[] = {
        "packet_header", "lexer_state", "arena_offset", "code_point", "queue_index",
        "symbol_table", "section_size", "payload_size", "frame_pointer", "opcode"
    };
    uint32_t seed = 10203, pos = 0;
    for (uint32_t i = 0; ; ++i) {
        char buf[2048];
        const char *f = field[next(&seed) % (sizeof field / sizeof *field)];
        unsigned width = 1 + next(&seed) % 1024;
        unsigned mask = next(&seed);
        int len = snprintf(buf, sizeof buf,
            "@export(\"%s_%u\") @target(x86_64_linux)\n"
            "fn update_%s_%u(values: [u32; %u], start_index: u32, limit: u32): u32\n"
            "    using [storage: Read[values]]\n"
            "    effects [read(values)]\n"
            "    bounds [stack = 32, heap = 0, steps = %u]\n"
            "    requires start_index <= limit\n"
            "    requires limit <= %u\n"
            "    ensures result == fold_mask(values, start_index, limit, 0x%08x)\n"
            "{\n"
            "    var accumulator: u32 = 0;\n"
            "    for cursor in start_index..limit {\n"
            "        let %s = values[cursor] & 0x%08x;\n"
            "        set accumulator = accumulator ^ %s;\n"
            "    }\n"
            "    return accumulator;\n"
            "}\n"
            "proof { assert fold_equivalent(values, start_index, limit) by induction(cursor); }\n\n"
            "@test(case_%u, \"boundary → zero\")\n"
            "fn check_%s_%u(values: [u32; %u]): bool {\n"
            "    return update_%s_%u(values, 0, 0) == 0;\n"
            "}\n\n", f, i, f, i, width, 4 * width + 2, width, mask, f, mask, f,
            i, f, i, width, f, i);
        CHECK(len > 0 && (size_t)len < sizeof buf);
        if ((unsigned)len > BYTES - pos) break;
        memcpy(dst + pos, buf, len);
        pos += len;
    }
    memset(dst + pos, '\n', BYTES - pos);
}

static double now(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t));
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void benchmark(void) {
    Byte *s = malloc(BYTES);
    Token *ref = malloc(BYTES * sizeof(Token));
    Token *out = malloc(BYTES * sizeof(Token));
    CHECK(s && ref && out);
    corpus(s);
    uint32_t total = scalar(s, BYTES, ref);
    uint32_t frequency[HEX + 1] = {0};
    for (uint32_t i = 0; i < total; ++i) ++frequency[ref[i].kind];
    CHECK(!frequency[ERROR]);
    for (int i = DELIM; i <= HEX; ++i) CHECK(frequency[i]);
    // One warm-up, then median CPU time with rotating order. Include all
    // token writes in timing; compare every token outside the timed region.
    double samples[3][TRIALS];
    for (int rep = -1; rep < TRIALS; ++rep) {
        for (int j = 0; j < 3; ++j) {
            int k = (j + rep + 1) % 3;
            double begin = now();
            uint32_t got = lex[k](s, BYTES, out);
            double elapsed = now() - begin;
            CHECK(got == total && !memcmp(ref, out, total * sizeof(Token)));
            if (rep >= 0) samples[k][rep] = elapsed;
        }
    }
    printf("bytes=%d tokens=%u\n", BYTES, total);
    puts("lexer,lex_mb_s,tokens_per_sec,exact_match_vs_scalar");
    for (int k = 0; k < 3; ++k) {
        double *t = samples[k];
        for (unsigned i = 1; i < TRIALS; ++i) {
            unsigned j = i;
            double value = t[i];
            while (j && t[j - 1] > value) {
                t[j] = t[j - 1];
                --j;
            }
            t[j] = value;
        }
        double sec = t[TRIALS / 2];
        printf("%s,%.3f,%.0f,1\n", names[k], BYTES / 1e6 / sec, total / sec);
    }
    free(out);
    free(ref);
    free(s);
}

int main(int argc, char **argv) {
    init_lexer();
    tests();
    if (argc == 2 && !strcmp(argv[1], "bench")) benchmark();
    else if (argc != 1) return 2;
    return 0;
}
