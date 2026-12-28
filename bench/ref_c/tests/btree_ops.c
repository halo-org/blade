#include "../btree_ops.c"
#include "cases.h"

static unsigned validate(uint32_t id, uint32_t low, uint32_t high, int depth, int *height) {
    check(id > 0 && id <= used && depth < 16, "invalid B-tree link");
    node *p = &pool[id];
    check(p->n <= max && (id == root || p->n >= min), "B-tree occupancy");
    unsigned total = p->n;
    for (unsigned i = 0; i <= p->n; ++i) {
        uint32_t end = i == p->n ? high : p->key[i];
        check(low < end, "B-tree order");
        check(!!p->child[i] == !!p->child[0], "B-tree node shape");
        if (p->child[i]) {
            total += validate(p->child[i], low, end, depth + 1, height);
        } else {
            if (*height == 0) *height = depth;
            check(*height == depth, "unbalanced B-tree");
        }
        low = end;
    }
    return total;
}

static void drain(unsigned n, int reverse) {
    used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) insert(reverse ? n + 1 - i : i);
    check(!lookup(0) && !lookup(n + 1), "B-tree absent key");
    for (unsigned i = 0; i < n; ++i) {
        int height = 0;
        check(validate(root, 0, n + 1, 1, &height) == n - i, "B-tree count");
        uint32_t key = reverse ? (i % 2 ? n - i / 2 : i / 2 + 1) : i * 117 % n + 1;
        check(lookup(key) == key, "lost key");
        remove_key(key);
        check(!lookup(key), "stale key");
    }
    check(!root, "B-tree did not drain");
}

/* Both insert and erase require a membership precondition. Exercise
   duplicate requests and missing deletes at the lookup boundary, then
   compare membership again after every operation. Reuse the full-size
   arrays as a compact command log and a pair of result columns. */
enum operation { probe, add, drop };
static uint32_t words;

static void command(enum operation op, uint32_t key, uint32_t expected) {
    check(words + 2 <= count, "tree trace capacity");
    queries[words] = op;
    queries[words + 1] = key;
    uint32_t prior = lookup(key);
    check(prior == expected, "unexpected prior membership");
    found[words++] = prior;
    if (op == add && !prior) insert(key);
    if (op == drop && prior) remove_key(key);
    uint32_t after = lookup(key);
    check(after == (op == add ? key : op == drop ? 0 : expected), "stale membership");
    found[words++] = after;
}

static void trace(uint32_t n, unsigned mode) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = mode == 1 ? UINT32_MAX - 2 * n - 1 : 0;
    for (uint32_t j = 0; j < n; ++j) {
        uint32_t i = j;
        if (mode == 1) i = n - 1 - j;
        if (mode == 2) i = j % 2 ? n - 1 - j / 2 : j / 2;
        uint32_t key = base + 2 * i + 1;
        command(add, key, 0);
        command(add, key, key);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "trace split count");
    if (n >= 8192) check(height >= 4, "expected cascading splits");
    /* Contiguous range probes include every gap in the sparse key set. */
    for (uint32_t j = 1; j <= 2 * n; ++j)
        command(probe, base + j, j % 2 ? base + j : 0);
    command(probe, UINT32_MAX, 0);
    for (uint32_t j = 0; j < n; ++j) {
        uint32_t i = mode == 0 ? j : mode == 1 ? n - 1 - j : (n / 2 + j) % n;
        uint32_t key = base + 2 * i + 1;
        command(drop, key, key);
        command(drop, key, 0);
        if (root && j % 64 == 0) {
            int h = 0;
            check(validate(root, 0, UINT32_MAX, 1, &h) == n - j - 1, "trace repair count");
        }
    }
    check(!root, "trace root did not collapse");
    feed(&words, sizeof words);
    feed(queries, words * sizeof *queries);
    observe(found, words * sizeof *found);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    drain(4096, 0);
    for (unsigned n = 1; n <= 2 * max + 2; ++n) drain(n, 1);
    drain(4096, 1);

    /* Ordered inserts force splits on the right spine. Remove alternately
       from the two extremes after a shuffled set of batched lookups. */
    uint64_t seed = 29;
    permute(queries, &seed);
    for (uint32_t i = 0; i < count; ++i) {
        inserts[i] = i + 1;
        removes[i] = i % 2 ? count - i / 2 : i / 2 + 1;
    }
    feed(inserts, sizeof inserts);
    feed(queries, sizeof queries);
    feed(removes, sizeof removes);
    run();
    check(!root && !memcmp(found, queries, sizeof found), "B-tree ordered workload");
    observe(found, sizeof found);
    const uint32_t sizes[] = {1, 7, 8, 14, 15, 16, 17, 31, 32, 127, 128, 129, 1024, 4096, 8192};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i)
        for (unsigned mode = 0; mode < 3; ++mode) trace(sizes[i], mode);
    finish_cases();
}
