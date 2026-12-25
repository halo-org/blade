#include "bench.h"

enum { count = 500000, degree = 8, min = degree - 1, max = degree * 2 - 1 };
const struct workload workload = {3 * count, "operations", UINT64_C(0xf6db51fbaddc45a4)};

/* Fixed-size, arena-backed B-tree. Zero is the null child index. */
typedef struct {
    unsigned n;
    uint32_t key[max], child[max + 1];
} node;
_Static_assert(sizeof(node) == 128, "node size");
static node pool[count / min + 3];
static uint32_t root, used;
static uint32_t inserts[count], queries[count], removes[count], found[count];

static void permute(uint32_t keys[], uint64_t *seed) {
    for (size_t i = 0; i < count; ++i) {
        size_t j = random64(seed) % (i + 1);
        keys[i] = keys[j];
        keys[j] = i + 1;
    }
}

void prepare(void) {
    uint64_t seed = 4;
    permute(inserts, &seed);
    permute(queries, &seed);
    permute(removes, &seed);
}

static uint32_t alloc_node(void) {
    check(++used < sizeof pool / sizeof *pool, "node pool exhausted");
    pool[used] = (node){0};
    return used;
}

static unsigned slot(const node *p, uint32_t key) {
    unsigned i = 0;
    while (i < p->n && p->key[i] < key) ++i;
    return i;
}

static uint32_t lookup(uint32_t key) {
    uint32_t id = root;
    while (id) {
        node *p = &pool[id];
        unsigned i = slot(p, key);
        if (i < p->n && p->key[i] == key) return p->key[i];
        id = p->child[i];
    }
    return 0;
}

/* Promote the median of a full child into a non-full parent. */
static void split(node *p, unsigned i) {
    node *left = &pool[p->child[i]];
    uint32_t id = alloc_node();
    node *right = &pool[id];
    left->n = right->n = min;
    memcpy(right->key, left->key + degree, min * sizeof(uint32_t));
    memcpy(right->child, left->child + degree, degree * sizeof(uint32_t));
    for (unsigned j = p->n; j > i; --j) {
        p->key[j] = p->key[j - 1];
        p->child[j + 1] = p->child[j];
    }
    p->key[i] = left->key[min];
    p->child[i + 1] = id;
    ++p->n;
}

/* The insert workload is a permutation, so every key is new. */
static void insert(uint32_t key) {
    if (pool[root].n == max) {
        uint32_t old = root;
        root = alloc_node();
        pool[root].child[0] = old;
        split(&pool[root], 0);
    }
    node *p = &pool[root];
    while (p->child[0]) {
        unsigned i = slot(p, key);
        if (pool[p->child[i]].n == max) {
            split(p, i);
            if (p->key[i] < key) ++i;
        }
        p = &pool[p->child[i]];
    }
    unsigned j = p->n++;
    while (j && p->key[j - 1] > key) {
        p->key[j] = p->key[j - 1];
        --j;
    }
    p->key[j] = key;
}

/* Repair an underfull child on the way back up. Rotate a sibling key
   through the parent, or merge the siblings with their separator. */
static void repair(node *p, unsigned i) {
    unsigned s = i == p->n ? i - 1 : i;
    node *a = &pool[p->child[s]], *b = &pool[p->child[s + 1]];
    if (a->n > min) {
        for (unsigned j = b->n; j; --j) {
            b->key[j] = b->key[j - 1];
            b->child[j + 1] = b->child[j];
        }
        b->child[1] = b->child[0];
        b->child[0] = a->child[a->n];
        b->key[0] = p->key[s];
        p->key[s] = a->key[--a->n];
        ++b->n;
    } else if (b->n > min) {
        a->key[a->n++] = p->key[s];
        a->child[a->n] = b->child[0];
        p->key[s] = b->key[0];
        for (unsigned j = 1; j < b->n; ++j) {
            b->key[j - 1] = b->key[j];
            b->child[j - 1] = b->child[j];
        }
        b->child[b->n - 1] = b->child[b->n];
        --b->n;
    } else {
        a->key[a->n++] = p->key[s];
        memcpy(a->key + a->n, b->key, b->n * sizeof(uint32_t));
        memcpy(a->child + a->n, b->child, (b->n + 1) * sizeof(uint32_t));
        a->n += b->n;
        for (unsigned j = s + 1; j < p->n; ++j) {
            p->key[j - 1] = p->key[j];
            p->child[j] = p->child[j + 1];
        }
        --p->n;
    }
}

static void erase(node *p, uint32_t key) {
    unsigned i = slot(p, key);
    int hit = i < p->n && p->key[i] == key;
    if (!p->child[0]) {
        check(hit, "missing deletion");
        for (unsigned j = i + 1; j < p->n; ++j) p->key[j - 1] = p->key[j];
        --p->n;
        return;
    }
    node *child = &pool[p->child[i]];
    if (hit) {
        node *pred = child;
        while (pred->child[0]) pred = &pool[pred->child[pred->n]];
        p->key[i] = key = pred->key[pred->n - 1];
    }
    erase(child, key);
    if (child->n < min) repair(p, i);
}

static void remove_key(uint32_t key) {
    erase(&pool[root], key);
    if (!pool[root].n) root = pool[root].child[0];
}

void run(void) {
    used = 0;
    root = alloc_node();
    for (size_t i = 0; i < count; ++i) insert(inserts[i]);
    for (size_t i = 0; i < count; ++i) found[i] = lookup(queries[i]);
    for (size_t i = 0; i < count; ++i) remove_key(removes[i]);
}

uint64_t checksum(void) {
    check(!root, "tree not empty");
    uint64_t h = 0;
    for (size_t i = 0; i < count; ++i) {
        check(found[i] == queries[i], "lookup mismatch");
        h = fold(h, found[i]);
    }
    return h;
}
