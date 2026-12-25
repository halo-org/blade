#include "../btree_ops.c"

static unsigned validate(uint32_t id, uint32_t low, uint32_t high, int depth, int *height) {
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

int main(void) {
    enum { n = 4096 };
    used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) insert(i);
    for (unsigned i = 0; i < n; ++i) {
        int height = 0;
        check(validate(root, 0, n + 1, 1, &height) == n - i, "B-tree count");
        uint32_t key = i * 117 % n + 1;
        check(lookup(key) == key, "lost key");
        remove_key(key);
        check(!lookup(key), "stale key");
    }
    check(!root, "B-tree did not drain");
}
