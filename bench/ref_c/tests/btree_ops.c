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
    finish_cases();
}
