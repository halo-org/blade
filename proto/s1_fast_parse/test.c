#include "fast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "case %u, line %d: %s\n", cases, __LINE__, #x); exit(1); \
} } while (0)

static unsigned cases, accepted;
static Parse parsers[] = {scalar, sse2, avx2};
static uint32_t offsets[3][4096];
static uint64_t spans[3][4096];

static bool gap(unsigned c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

/* Independent span walk. Every non-space byte must belong to exactly
 * one head, literal or delimiter; child subtrees must tile each list. */
static unsigned walk(const Arena *a, const uint8_t *s, unsigned id, unsigned *pos,
                     unsigned depth, unsigned *peak) {
    CHECK(id < a->count && next(a,id) > id && next(a,id) <= a->count);
    while (*pos < a->cursor && gap(s[*pos])) (*pos)++;
    CHECK(begin(a,id) == *pos && *pos < a->cursor);
    bool form = s[*pos] == '(';
    CHECK(form == (tag(a,id) <= BOR || tag(a,id) == HEAD));
    if (form) {
        (*pos)++;
        depth++;
        CHECK(depth <= MAX_DEPTH);
        if (depth > *peak) *peak = depth;
        while (*pos < a->cursor && gap(s[*pos])) (*pos)++;
    }
    unsigned first = *pos;
    if (tag(a,id) == BYTES) {
        CHECK(first < a->cursor && s[first] == '"');
        (*pos)++;
        while (*pos < a->cursor && s[*pos] != '"') *pos += s[*pos] == '\\' ? 2 : 1;
        CHECK(*pos < a->cursor);
        (*pos)++;
    } else {
        while (*pos < a->cursor && !gap(s[*pos]) && s[*pos] != ')' && s[*pos] != '(') (*pos)++;
        CHECK(*pos > first);
    }
    unsigned child = id+1;
    if (form) {
        while (child < next(a,id)) child = walk(a, s, child, pos, depth, peak);
        while (*pos < a->cursor && gap(s[*pos])) (*pos)++;
        CHECK(*pos < a->cursor && s[*pos] == ')');
        (*pos)++;
    }
    CHECK(child == next(a,id) && end(a,id) == *pos);
    return child;
}

/* Expect -1 for differential mutations. Exact-size inputs expose tail
 * overreads to ASan; vary the starting address independently of the text. */
static unsigned trial(const void *text, size_t n, int expect, unsigned capacity) {
    cases++;
    unsigned pad = cases % 64;
    uint8_t *buf = malloc(pad + n + !n);
    CHECK(buf && capacity < 4096);
    uint8_t *s = buf + pad;
    memcpy(s, text, n);
    Arena ref = {0};
    bool valid = false;
    for (unsigned k = 0; k < 3; k++) {
        Arena a = {.origin=offsets[k], .extent=spans[k], .capacity=capacity};
        memset(a.origin, k+1, capacity * sizeof *a.origin);
        memset(a.extent, k+1, capacity * sizeof *a.extent);
        a.origin[capacity] = 99;
        a.extent[capacity] = 47;
        bool ok = parsers[k](&a, s, n);
        CHECK(a.origin[capacity] == 99 && a.extent[capacity] == 47);
        CHECK(a.count <= capacity && a.cursor <= n);
        if (!k) {
            if (expect >= 0 && ok != expect) {
                fprintf(stderr, "unexpected parse=%d at %u: %.*s\n",ok,a.cursor,(int)n,s);
                exit(1);
            }
            ref = a;
            valid = ok;
        } else {
            CHECK(ok == valid && a.cursor == ref.cursor && a.count == ref.count);
            CHECK(a.peak_depth == ref.peak_depth);
            CHECK(!memcmp(a.origin, ref.origin, a.count * sizeof *a.origin));
            CHECK(!memcmp(a.extent, ref.extent, a.count * sizeof *a.extent));
        }
    }
    if (valid) {
        unsigned at = 0, peak = 0;
        CHECK(ref.cursor == n && walk(&ref, s, 0, &at, 0, &peak) == ref.count);
        while (at < n && gap(s[at])) at++;
        CHECK(at == n && peak == ref.peak_depth);
        accepted++;
    } else CHECK(!ref.count);
    free(buf);
    return ref.count;
}

static const char module[] =
    "(module Demo.io (export eval) (import Runtime)\n"
    "  (axiom os (trusted io)) (meta target \"x86-64\")\n"
    "  (enum Choice u8 (first 0) (second 1 u32))\n"
    "  (struct Pair (layout 8 4) (lo u32 0) (hi u32 4))\n"
    "  (type Words (array u32 16)) (const mask u32 0xFf)\n"
    "  (fn eval (params (input (mut-slice u32)) (x u32)) u32\n"
    "    (uses (read input)) (bounds (stack 16) (heap 0) (steps 256))\n"
    "    (spec (requires (> (len input) 0)) (ensures (== result x)))\n"
    "    (proof (by same input) (show (== result x)))\n"
    "    (body (let y (at input 0)) (var counter u32 y)\n"
    "      (set! counter (+ counter 1)) (return x))))";

static void boundaries(void) {
    static const char *const atoms[] = {
        "a", "_n", "a.b-c_9", "true", "false", "0", "123456789", "0x0123456789aAbB",
        "\"str ( ) \\n \\\" text \\\\ \"", "\"\"", "(not true)", "(  len\tx )", "(f(a)(b))",
        "(invariant_foo 2)", "(foo.bar x)", "(<< x 1)", "(<= x y)", "(!= 0 1)"
    };
    static const char *const bad[] = {
        "", "nil", "()", ")", "(x", "(true)", "(false)", "(nil)", "(12 1)", "(set! x 0)",
        "00", "123u8", "0Xab", "0x", "0x00g", "-1", "9name", ".x", "x.", "x--y", "x-",
        "(== 1)", "(>= 1 2 3)", "+", "(+)", "(! 2)", "\"abc", "\"x\"y", "\"\\t\"", "\"\n\"",
        "\"abc\\", "\"\\x7f\"", "x;comment", "x #comment", "(a (b)", "(x))", "\xff", "\v"
    };
    char buf[4096];
    for (unsigned gap = 0; gap < 96; gap++) {
        for (unsigned pass = 0; pass < 2; pass++) {
            const char *const *list = pass ? bad : atoms;
            unsigned count = pass ? sizeof bad / sizeof *bad : sizeof atoms / sizeof *atoms;
            for (unsigned i = 0; i < count; i++) {
                const char *expr = list[i];
                int n = snprintf(buf,sizeof buf,"(module M(export)(import)(const value u32 %*s%s))%80s",
                                 gap, "", expr, "");
                trial(buf, n, !pass, 4095);
            }
        }
        int n = snprintf(buf,sizeof buf,"%*s(module M(export)(import)(const value u32 %0200u))",gap,"",0);
        trial(buf,n,0,4095);
        n = snprintf(buf,sizeof buf,"%*s(module M(export)(import)(const value u32 %s))",gap,"",
                     "very_long_name_that_crosses_two_32_byte_boundaries_without_a_separator_and_keeps_going");
        trial(buf,n,1,4095);
    }
    for (unsigned depth = MAX_DEPTH-1; depth <= MAX_DEPTH+1; depth++) {
        int n = sprintf(buf,"(module M(export)(import)(const x u32 ");
        for (unsigned i = 2; i < depth; i++) n += sprintf(buf+n,"(f ");
        buf[n++] = 'x';
        for (unsigned i = 0; i < depth; i++) buf[n++] = ')';
        trial(buf,n,depth <= MAX_DEPTH,4095);
        trial(buf,n-1,0,4095);
    }
    for (unsigned c = 0; c <= UINT8_MAX; c++) {
        int n = snprintf(buf,sizeof buf,"(module M(export)(import)(const result u8 name%cpart))%96s",c,"");
        bool valid = (c|32u)-'a' < 26 || c-'0' < 10 || c=='_' || c=='-' || c=='.';
        trial(buf,n,valid,4095);
    }
}

static void fuzz(void) {
    uint32_t state = 73;
    char data[sizeof module];
    for (unsigned i = 0; i < 20000; i++) {
        memcpy(data, module, sizeof module);
        state = state * 1664525u + 1013904223u;
        unsigned pos = state % (sizeof module - 1);
        data[pos] ^= (state >> 24) | 1;
        trial(data, sizeof module - 1,-1,4095);
    }
}

int main(void) {
    unsigned len = sizeof module - 1;
    unsigned need = trial(module,len,1,4095);
    trial(module,len,1,need);
    trial(module,len,0,need-1);
    trial(module,len,0,0);
    for (unsigned i = 0; i < len; i++) trial(module,i,0,4095);
    trial(module,sizeof module,0,4095); /* trailing NUL */
    /* The final close at the byte limit needs an exclusive end of 2^24. */
    char *large = malloc(MAX_SOURCE+1);
    CHECK(large);
    memset(large, ' ', MAX_SOURCE+1);
    memcpy(large + MAX_SOURCE-len, module, len);
    trial(large, MAX_SOURCE, 1, 4095);
    trial(large, MAX_SOURCE+1, 0, 4095);
    free(large);
    boundaries();
    fuzz();
    printf("parity_cases=%u valid=%u invalid=%u\n", cases,accepted,cases-accepted);
    return 0;
}
