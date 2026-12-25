#include "common.h"
#include "blade.h"
#include "k3.h"

/* Exact finite-domain VCGen. Compare u64 lexicographically: higher equal
   limbs cancel, so the first different u16 pair decides the order. Prove
   x<=a, b<=y |- x+strict<=y in two independently checked proof formats. */
static VC vc;
static Result result;
static struct { int a, b; bool strict, valid; } cache[2048];
unsigned obligations, certificates;

static bool kernel(int a, int b, int strict) {
    K3Goal goal = {
        .atoms = 3, .hyps = 2,
        .atom = {
            {.op = K3_GE, .linear = {a, -1, 0}},
            {.op = K3_GE, .linear = {-b, 0, 1}},
            {.op = K3_GE, .linear = {-strict, -1, 1}}
        },
        .hyp = {{.pos = 1}, {.pos = 2}}, .goal = {.pos = 4}
    };
    const uint8_t proof[] = {K3_HYP, 0, K3_HYP, 1, K3_FARKAS, 2, 2, 1, 1};
    K3Arena scratch;
    return k3_check(&goal, proof, sizeof proof, &scratch) != 0;
}

void require_order(int node, const char *reason, uint64_t left, uint64_t right, bool strict) {
    int shift = 48;
    while (shift && left >> shift == right >> shift) shift -= 16;
    int a = (left >> shift) & 65535, b = (right >> shift) & 65535;
    unsigned slot = (a * 257u + b * 7u + strict) % 2048;
    obligations++;
    if (cache[slot].valid && cache[slot].a == a && cache[slot].b == b &&
        cache[slot].strict == strict) return;
    init(&vc);
    int x = integer(&vc), y = integer(&vc);
    assume(&vc, le(&vc, x, 0, a));
    assume(&vc, le(&vc, 0, y, -b));
    assume(&vc, -le(&vc, x, y, -strict));
    solve(&vc, &result);
    if (result.verdict == SAT && check(&vc, &result)) reject(node, reason, left, right);
    if (result.verdict != UNSAT || !check(&vc, &result) || !kernel(a, b, strict))
        reject(node, "proof.rejected", left, right);
    cache[slot].a = a;
    cache[slot].b = b;
    cache[slot].strict = strict;
    cache[slot].valid = true;
    certificates++;
}
