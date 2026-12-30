#include "../btree_ops.c"
#include "cases.h"

static unsigned validate(uint32_t id, uint64_t low, uint64_t high, int depth, int *height) {
    check(id > 0 && id <= used && depth < 16, "invalid B-tree link");
    node *p = &pool[id];
    check(p->n <= max && (id == root || p->n >= min), "B-tree occupancy");
    unsigned total = p->n;
    for (unsigned i = 0; i <= p->n; ++i) {
        uint64_t end = i == p->n ? high : p->key[i];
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
    if (op == add && !prior) {
        if (!root) root = alloc_node();
        insert(key);
    }
    if (op == drop && prior) remove_key(key);
    uint32_t after = lookup(key);
    check(after == (op == add ? key : op == drop ? 0 : expected), "stale membership");
    found[words++] = after;
}

static void finish_trace(void) {
    check(!root, "trace root did not collapse");
    feed(&words, sizeof words);
    feed(queries, words * sizeof *queries);
    complete(found, words * sizeof *found);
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
    finish_trace();
}

/* Interleave splits, merges and reinsertions. An endpoint stays live
   until the end so an empty reference set never needs a fresh root. */
static void churn(unsigned n, unsigned mode) {
    unsigned char present[1024] = {0};
    uint64_t seed = 8 * n + mode;
    uint32_t anchor = mode % 2 ? UINT32_MAX - 1 : 1;
    uint32_t stride = (UINT32_MAX - 2) / (n + 1);
    check(n <= sizeof present && stride > 1, "key domain");
    words = used = 0;
    root = alloc_node();
    command(add, anchor, 0);
    unsigned live = 1;
    for (unsigned step = 0; step < 12 * n; ++step) {
        unsigned i = random64(&seed) % n;
        uint32_t key = (i + 1) * stride;
        /* Alternate growth and contraction. A separate bitmap models
           membership even on duplicate inserts and absent deletes. */
        enum operation op = (step / n) % 2 ? drop : add;
        unsigned choice = random64(&seed) % 8;
        if (choice == 0) op = probe;
        else if (choice <= 2) op = op == add ? drop : add;
        command(op, key, present[i] ? key : 0);
        live -= present[i];
        if (op != probe) present[i] = op == add;
        live += present[i];
        if (step % 64 == 0) {
            int height = 0;
            check(validate(root, 0, UINT32_MAX, 1, &height) == live, "churn size");
        }
    }
    for (unsigned j = 0; j < n; ++j) {
        unsigned i = mode < 2 ? j : n - 1 - j;
        uint32_t key = (i + 1) * stride;
        command(drop, key, present[i] ? key : 0);
    }
    command(drop, anchor, anchor);
    finish_trace();
}

/* Drain by deleting a live root separator on every step. After each
   collapse rebuild in the same arena without resetting the allocator.
   Alternate unsigned endpoints with neighbors across the sign boundary. */
static uint32_t edge(unsigned i) {
    switch (i % 4) {
        case 0: return UINT32_MAX - i / 4;
        case 1: return 1 + i / 4;
        case 2: return INT32_MAX - i / 4;
        default: return (UINT32_C(1) << 31) + i / 4;
    }
}

static void separators(unsigned n) {
    words = used = 0;
    root = alloc_node();
    for (unsigned round = 0; round < 4; ++round) {
        unsigned before = used;
        for (unsigned i = 0; i < n; ++i) {
            uint32_t k = edge(round % 2 ? n - i - 1 : i);
            command(add, k, 0);
            command(add, k, k);
        }
        if (round) check(used > before, "missing fresh root");
        command(probe, 0, 0);
        for (unsigned left = n; left; --left) {
            if (left <= 32 || left % 64 == 0 || left == n) {
                int height = 0;
                check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == left,
                      "separator count");
            }
            node *p = &pool[root];
            unsigned index = round == 0 ? 0 : round == 1 ? p->n - 1 :
                             round == 2 ? p->n / 2 : (left % 2 ? 0 : p->n - 1);
            uint32_t k = p->key[index];
            command(drop, k, k);
            command(drop, k, 0);
        }
        check(!root, "root did not collapse");
        for (unsigned i = 0; i < n; ++i) command(probe, edge(i), 0);
    }
    finish_trace();
}

/* Slide a full window across the sign boundary, replacing every key
   twice. Alternate which operation runs first at the occupancy limit. */
static void slide(unsigned n, unsigned grow_first) {
    words = used = 0;
    root = alloc_node();
    uint32_t first = (UINT32_C(1) << 31) - n;
    for (unsigned i = 0; i < n; ++i) command(add, first + i, 0);
    for (unsigned i = 0; i < 2 * n; ++i) {
        uint32_t old = first + i, next = old + n;
        if (grow_first) command(add, next, 0);
        command(drop, old, old);
        if (!grow_first) command(add, next, 0);
        command(probe, old, 0);
        command(probe, old + 1, old + 1);
        command(probe, next, next);
        int height = 0;
        check(validate(root, old, next + 1, 1, &height) == n, "sliding window");
    }
    for (unsigned i = 3 * n; i > 2 * n; --i) command(drop, first + i - 1, first + i - 1);
    finish_trace();
}

/* Exchange the two halves of each key pair one at a time. Rotate the
   removal point and alternate whether the tree grows or shrinks first. */
static void exchange(unsigned n, unsigned rotation) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 0; i < n; ++i) command(add, edge(2 * i), 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned pair = 2 * ((i + rotation) % n);
        uint32_t old = edge(pair), next = edge(pair + 1);
        if (i % 2) command(add, next, 0);
        command(drop, old, old);
        if (!(i % 2)) command(add, next, 0);
        command(probe, old, 0);
        command(probe, next, next);
        int height = 0;
        check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "exchange count");
    }
    for (unsigned i = n; i; --i) {
        uint32_t key = edge(2 * i - 1);
        command(drop, key, key);
    }
    finish_trace();
}

/* At the first two split thresholds, remove one key or a pair at
   every slot. Verify both neighbors, then refill in reverse order. */
static void holes(unsigned n, int reverse, unsigned width) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = INT32_MAX - n / 2;
    for (unsigned i = 0; i < n; ++i) command(add, base + i, 0);
    for (unsigned i = 0; i + width <= n; ++i) {
        unsigned slot = reverse ? n - width - i : i;
        uint32_t key = base + slot;
        for (unsigned j = 0; j < width; ++j) command(drop, key + j, key + j);
        command(probe, key - 1, slot ? key - 1 : 0);
        command(probe, key + width, slot + width < n ? key + width : 0);
        int height = 0;
        check(validate(root, base - 1, base + n, 1, &height) == n - width, "hole count");
        for (unsigned j = width; j; --j) command(add, key + j - 1, 0);
    }
    for (unsigned i = n; i; --i) command(drop, base + i - 1, base + i - 1);
    finish_trace();
}

/* Delete every other key, then refill the gaps in descending order.
   Check all keys at half occupancy and again after rebuilding. */
static void alternating(unsigned n, unsigned parity) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 0; i < n; ++i) command(add, edge(i), 0);
    for (unsigned i = parity; i < n; i += 2) command(drop, edge(i), edge(i));
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == (n + parity) / 2,
          "alternating deletes");
    for (unsigned i = 0; i < n; ++i) command(probe, edge(i), i % 2 == parity ? 0 : edge(i));
    for (unsigned i = n; i; --i)
        if ((i - 1) % 2 == parity) command(add, edge(i - 1), 0);
    height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "alternating inserts");
    for (unsigned i = 0; i < n; ++i) command(probe, edge(i), edge(i));
    for (unsigned i = 0; i < n; ++i) command(drop, edge(i), edge(i));
    finish_trace();
}

/* Remove each of four key bands in turn, keeping the other three
   live. Probe every key before filling the hole in reverse order. */
static void bands(unsigned n, unsigned first) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = n; i; --i) command(add, edge(i - 1), 0);
    for (unsigned round = 0; round < 4; ++round) {
        unsigned band = (first + round) % 4, left = n;
        for (unsigned i = band; i < n; i += 4) {
            command(drop, edge(i), edge(i));
            command(drop, edge(i), 0);
            --left;
        }
        int height = 0;
        check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == left, "band deletion");
        for (unsigned i = 0; i < n; ++i) command(probe, edge(i), i % 4 == band ? 0 : edge(i));
        for (unsigned i = n; i; --i)
            if ((i - 1) % 4 == band) command(add, edge(i - 1), 0);
    }
    for (unsigned i = 0; i < n; ++i) command(drop, edge(i), edge(i));
    finish_trace();
}

/* Replace half of a cyclic range before restoring the keys in the
   opposite order. Keep at least half the original keys live throughout. */
static void replace_half(unsigned n, unsigned phase) {
    words = used = 0;
    root = alloc_node();
    unsigned first = n * phase / 4;
    for (unsigned i = 0; i < n; ++i) command(add, edge(i), 0);
    for (unsigned i = 0; i < n / 2; ++i) {
        unsigned index = (first + i) % n;
        command(drop, edge(index), edge(index));
        command(add, edge(index + n), 0);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "replacement count");
    for (unsigned i = n; i; --i) {
        unsigned index = (first + i - 1) % n;
        int moved = i <= n / 2;
        command(probe, edge(index), moved ? 0 : edge(index));
        command(drop, edge(index + n), moved ? edge(index + n) : 0);
        command(add, edge(index), moved ? 0 : edge(index));
    }
    for (unsigned i = 0; i < n; ++i) command(drop, edge(i), edge(i));
    finish_trace();
}

/* Widen a central gap, probing both surviving edges after each erase.
   Refill the gap from its edges, alternating high and low keys. */
static void hollow(unsigned n, unsigned reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n / 2;
    for (unsigned i = 0; i < n; ++i) command(add, base + (reverse ? n - i - 1 : i), 0);
    uint32_t lo = base + n / 2, hi = lo;
    for (unsigned i = 0; i < n / 2; ++i) {
        uint32_t key = i % 2 == reverse ? --lo : hi++;
        command(drop, key, key);
        command(probe, lo - 1, lo - 1);
        command(probe, hi, hi);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n - n / 2, "central gap");
    while (lo < hi) {
        command(add, --hi, 0);
        if (lo < hi) command(add, lo++, 0);
    }
    for (unsigned i = 0; i < n; ++i) command(drop, base + i, base + i);
    finish_trace();
}

/* Replace each key with one of its immediate neighbors. Keep the
   size fixed across pairs of operations and reverse the final drain. */
static void migrate(unsigned n, int descending) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - 2 * n;
    for (unsigned i = 0; i < n; ++i) command(add, base + 4 * i, 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? n - i - 1 : i;
        uint32_t key = base + 4 * j;
        uint32_t neighbor = j % 2 ? key - 1 : key + 1;
        command(add, neighbor, 0);
        command(drop, key, key);
        command(probe, neighbor, neighbor);
        command(probe, key, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "migrated keys");
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? i : n - i - 1;
        uint32_t key = base + 4 * j;
        uint32_t neighbor = j % 2 ? key - 1 : key + 1;
        command(drop, neighbor, neighbor);
    }
    finish_trace();
}

/* Grow two bands from opposite ends of the key space. Drain them
   in lockstep, both ascending or both descending, so each operation
   pairs an outer edge of one band with the inner edge of the other. */
static void extremes(unsigned n, int descending) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 0; i < n; ++i) {
        command(add, i + 1, 0);
        command(add, UINT32_MAX - i, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == 2 * n, "two bands");
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? n - 1 - i : i;
        uint32_t low = j + 1, high = UINT32_MAX - (n - 1 - j);
        command(drop, low, low);
        command(probe, high, high);
        command(drop, high, high);
        command(probe, low, 0);
    }
    finish_trace();
}

/* Collapse the root without resetting the arena. Reopen in reverse
   order with the same keys, checking for stale membership on both sides
   of the unsigned midpoint before and after each insertion. */
static void reopen(unsigned n, int descending) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n;
    for (int pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < n; ++i) {
            uint32_t key = base + 2 * (descending ? n - 1 - i : i);
            command(probe, key, 0);
            command(add, key, 0);
            command(add, key, key);
            command(probe, key + 1, 0);
        }
        int height = 0;
        check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "reopened keys");
        for (unsigned i = 0; i < n; ++i) {
            uint32_t key = base + 2 * (descending ? i : n - 1 - i);
            command(drop, key, key);
            command(drop, key, 0);
        }
        check(!root, "reopen after empty tree");
        descending = !descending;
    }
    finish_trace();
}

/* Pair keys that differ only in the most significant bit. Remove
   alternating copies, check the survivor and restore the missing key
   in reverse order before draining the two halves together. */
static void twins(unsigned n, unsigned phase) {
    const uint32_t bit = UINT32_C(1) << 31;
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) {
        command(add, i, 0);
        command(add, bit | i, 0);
    }
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = (i + phase) % 2 ? bit | i : i;
        command(drop, key, key);
        command(probe, key ^ bit, key ^ bit);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "surviving twins");
    for (unsigned i = n; i; --i) {
        uint32_t key = (i + phase) % 2 ? bit | i : i;
        command(probe, key, 0);
        command(add, key, 0);
    }
    for (unsigned i = 1; i <= n; ++i) {
        command(drop, bit | i, bit | i);
        command(drop, i, i);
    }
    finish_trace();
}

/* Replace the outermost keys of a contiguous middle band with
   keys at the opposite end of the domain. Empty the middle while
   keeping the population fixed, then drain the new bands inward. */
static void scatter(unsigned n, unsigned phase) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n / 2;
    for (unsigned i = 0; i < n; ++i) command(add, base + i, 0);
    for (unsigned i = 0; i < n; ++i) {
        int left = (i + phase) % 2;
        uint32_t key = base + (left ? i / 2 : n - 1 - i / 2);
        uint32_t dest = left ? UINT32_MAX - i / 2 : i / 2 + 1;
        command(drop, key, key);
        command(add, dest, 0);
        command(probe, key, 0);
        command(probe, dest, dest);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "scattered bands");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = (i + phase) % 2 ? UINT32_MAX - i / 2 : i / 2 + 1;
        command(drop, key, key);
    }
    finish_trace();
}

/* Insert alternating keys across the unsigned midpoint. Fill each
   gap from the opposite direction, then remove its old neighbor and
   check that a duplicate insertion leaves the replacement intact. */
static void interleave(unsigned n, int descending) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n;
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? n - 1 - i : i;
        command(add, base + 2 * j, 0);
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? i : n - 1 - i;
        uint32_t key = base + 2 * j;
        command(add, key + 1, 0);
        command(drop, key, key);
        command(add, key + 1, key + 1);
        command(probe, key, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == n, "interleaved keys");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = base + 2 * i + 1;
        command(drop, key, key);
    }
    finish_trace();
}

/* Grow two sparse bands toward each other. Replace every high key
   with its predecessor before deleting both bands in lockstep. */
static void shift_high(unsigned n, int descending) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 0; i < n; ++i) {
        command(add, 2 * i + 1, 0);
        command(add, UINT32_MAX - 2 * i, 0);
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? i : n - 1 - i;
        uint32_t key = UINT32_MAX - 2 * j;
        command(drop, key, key);
        command(add, key - 1, 0);
        command(probe, key, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT64_C(1) << 32, 1, &height) == 2 * n, "shifted high band");
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = descending ? n - 1 - i : i;
        uint32_t low = 2 * j + 1, high = UINT32_MAX - low;
        command(drop, low, low);
        command(drop, high, high);
    }
    finish_trace();
}

/* Reflect a sparse set through the unsigned midpoint. After each
   move, insert the new key again and try to delete the vacated one.
   Drain the reflected set in reverse insertion order. */
static void cross_midpoint(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mid = UINT32_C(1) << 31;
    for (unsigned i = 0; i < n; ++i) command(add, mid - 2 * i - 1, 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = reverse ? n - 1 - i : i;
        uint32_t low = mid - 2 * j - 1, high = mid + 2 * j;
        command(add, high, 0);
        command(drop, low, low);
        command(add, high, high);
        command(drop, low, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "reflected keys");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = mid + 2 * (reverse ? i : n - 1 - i);
        command(drop, key, key);
    }
    finish_trace();
}

/* Insert pairs straddling a low-word carry, then replace each pair
   by its missing midpoint. Check the survivor after each deletion. */
static void fill_centers(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = i << 16;
        command(add, key - 1, 0);
        command(add, key + 1, 0);
    }
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = (reverse ? n + 1 - i : i) << 16;
        command(add, key, 0);
        command(drop, key - 1, key - 1);
        command(probe, key, key);
        command(drop, key + 1, key + 1);
        command(probe, key, key);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "missing midpoint");
    for (unsigned i = 1; i <= n; ++i) command(drop, i << 16, i << 16);
    finish_trace();
}

/* Move a contiguous run one key at a time. Reinsert the hole left by
   the previous delete, including after a root split or contraction. */
static void slide_one(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n / 2;
    for (unsigned i = 1; i <= n; ++i) command(add, base + i, 0);
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = base + (reverse ? n + 1 - i : i);
        uint32_t hole = reverse ? key + 1 : key - 1;
        command(drop, key, key);
        command(add, hole, 0);
        command(probe, key, 0);
        command(probe, hole, hole);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "shifted run");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = base + i + (reverse ? 2 : 0);
        command(drop, key, key);
    }
    finish_trace();
}

/* Exchange the lower and upper halves of the key space, moving
   from the outside in or the inside out. Insert before deleting so a
   full node can split even when the final occupancy is unchanged. */
static void mirror_keys(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) command(add, 3 * i, 0);
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = 3 * (reverse ? n + 1 - i : i);
        uint32_t mirror = UINT32_MAX - key;
        command(add, mirror, 0);
        command(drop, key, key);
        command(probe, key, 0);
        command(add, mirror, mirror);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "mirrored tree");
    for (unsigned i = 1; i <= n; ++i) command(drop, UINT32_MAX - 3 * i, UINT32_MAX - 3 * i);
    finish_trace();
}

/* Close the gaps in a sparse run, moving the smallest key first so
   no destination still holds a source. Reflecting the keys reverses
   both traversal order and the direction of each move. */
static void squeeze(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mask = reverse ? UINT32_MAX : 0;
    for (unsigned i = 1; i <= n; ++i) command(add, mask ^ (4 * i), 0);
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t src = mask ^ (4 * i), dst = mask ^ i;
        command(drop, src, src);
        command(probe, dst, 0);
        command(add, dst, 0);
        command(drop, src, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "compacted keys");
    for (unsigned i = n; i; --i) command(drop, mask ^ i, mask ^ i);
    finish_trace();
}

/* Spread a contiguous run into every fourth position. Moving in
   descending rank frees the destinations that were once occupied.
   Probe both the new position and the hole left by the old key. */
static void spread(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mask = reverse ? UINT32_MAX : 0;
    for (unsigned i = 1; i <= n; ++i) command(add, mask ^ i, 0);
    for (unsigned i = n; i; --i) {
        uint32_t src = mask ^ i, dst = mask ^ (4 * i + 1);
        command(drop, src, src);
        command(add, dst, 0);
        command(probe, dst, dst);
        command(probe, src, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "spread keys");
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = mask ^ (4 * i + 1);
        command(drop, key, key);
    }
    finish_trace();
}

/* Rotate a consecutive interval across the unsigned midpoint by
   two keys at a time. Each removed key becomes a hole and each
   insertion extends the other side of the tree. */
static void slide_pair(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mask = reverse ? UINT32_MAX : 0;
    uint32_t base = (UINT32_C(1) << 31) - n;
    for (unsigned i = 0; i < n; ++i) command(add, mask ^ (base + i), 0);
    for (unsigned i = 0; i < n; i += 2) {
        uint32_t old = base + i;
        command(drop, mask ^ old, mask ^ old);
        if (i + 1 < n) command(drop, mask ^ (old + 1), mask ^ (old + 1));
        if (i + 1 < n) command(add, mask ^ (old + n + 1), 0);
        command(add, mask ^ (old + n), 0);
        command(probe, mask ^ old, 0);
        command(probe, mask ^ (old + n), mask ^ (old + n));
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "paired slide");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = mask ^ (base + n + i);
        command(drop, key, key);
    }
    finish_trace();
}

/* Place two keys in each 1024-key band. Their offsets approach one
   another then cross. Remove the smaller offset first in every band
   and drain the remaining keys in reverse order. */
static void fold_pairs(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mask = reverse ? UINT32_MAX : 0;
    uint32_t base = UINT32_C(1) << 30;
    for (unsigned i = 0; i < n; ++i) command(add, mask ^ (base + 1024 * i + i), 0);
    for (unsigned i = n; i-- > 0;)
        command(add, mask ^ (base + 1024 * i + 1023 - i), 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned offset = i < 512 ? i : 1023 - i;
        uint32_t key = mask ^ (base + 1024 * i + offset);
        command(drop, key, key);
        command(probe, key, 0);
        command(probe, key ^ 1023, key ^ 1023);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "folded pairs");
    for (unsigned i = n; i-- > 0;) {
        unsigned offset = i < 512 ? 1023 - i : i;
        uint32_t key = mask ^ (base + 1024 * i + offset);
        command(drop, key, key);
    }
    finish_trace();
}

/* Replace alternate middle keys by the low or high end of their
   three-key interval. Probe both the abandoned middle and the unused
   end, then drain even and odd intervals separately. */
static void widen_gaps(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t mask = reverse ? UINT32_MAX : 0;
    for (unsigned i = 0; i < n; ++i) command(add, mask ^ (3 * i + 2), 0);
    for (unsigned i = n; i-- > 0;) {
        uint32_t mid = mask ^ (3 * i + 2);
        uint32_t left = mask ^ (3 * i + 1), right = mask ^ (3 * i + 3);
        command(add, i % 2 ? right : left, 0);
        command(drop, mid, mid);
        command(probe, mid, 0);
        command(probe, i % 2 ? left : right, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "shifted intervals");
    for (unsigned parity = 0; parity < 2; ++parity) {
        for (unsigned i = parity; i < n; i += 2) {
            uint32_t key = mask ^ (3 * i + 1 + 2 * parity);
            command(drop, key, key);
        }
    }
    finish_trace();
}

/* Replace every key by its high-bit twin. Alternate removals at
   the ends of the original range and probe both versions before
   draining the new range in reverse insertion order of the originals. */
static void toggle_high(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t high = UINT32_C(1) << 31, mask = reverse ? UINT32_MAX : 0;
    for (unsigned i = 0; i < n; ++i) command(add, mask ^ (i + 1), 0);
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = mask ^ (i % 2 ? n - i / 2 : i / 2 + 1);
        uint32_t twin = key ^ high;
        command(add, twin, 0);
        command(drop, key, key);
        command(probe, twin, twin);
        command(probe, key, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "high-bit replacement");
    for (unsigned i = n; i > 0; --i) {
        uint32_t twin = mask ^ high ^ i;
        command(drop, twin, twin);
    }
    finish_trace();
}

/* Replace each key with its immediate neighbor across the unsigned
   midpoint. Insert before dropping the old key, alternating the two
   ends, then drain from the opposite direction. */
static void fill_neighbors(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - n;
    for (unsigned i = 0; i < n; ++i) command(add, base + 2 * i + reverse, 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = i % 2 ? n - 1 - i / 2 : i / 2;
        uint32_t old = base + 2 * j + reverse;
        uint32_t next = base + 2 * j + !reverse;
        command(add, next, 0);
        command(drop, old, old);
        command(add, next, next);
        command(probe, old, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "neighbor replacements");
    for (unsigned i = n; i > 0; --i) {
        uint32_t key = base + 2 * (i - 1) + !reverse;
        command(drop, key, key);
    }
    finish_trace();
}

/* Empty one parity of a sparse tree at a time. Check that a new key
   in each hole is still visible after deleting the opposite parity. */
static void stagger(unsigned n, unsigned first) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - 2 * n;
    for (unsigned i = 0; i < n; ++i) command(add, base + 4 * i, 0);
    for (unsigned pass = 0; pass < 2; ++pass) {
        unsigned parity = first ^ pass;
        for (unsigned i = parity; i < n; i += 2) {
            uint32_t key = base + 4 * i;
            command(drop, key, key);
            command(drop, key, 0);
        }
        for (unsigned i = parity; i < n; i += 2)
            command(add, base + 4 * i + 1 + parity, 0);
        int height = 0;
        check(validate(root, 0, UINT32_MAX, 1, &height) == n, "staggered keys");
    }
    for (unsigned i = n; i > 0; --i) {
        uint32_t key = base + 4 * (i - 1) + 1 + (i - 1) % 2;
        command(probe, key, key);
        command(drop, key, key);
    }
    finish_trace();
}

/* Fill the holes between even keys in the reverse insertion order.
   Delete each original key and probe it and its new neighbor before
   draining the remaining keys in the opposite direction. */
static void interpose(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = (UINT32_C(1) << 31) - 2 * (n / 2);
    for (unsigned i = 0; i < n; ++i)
        command(add, base + 2 * (reverse ? n - 1 - i : i), 0);
    for (unsigned i = 0; i < n; ++i)
        command(add, base + 2 * (reverse ? i : n - 1 - i) + 1, 0);
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = base + 2 * (reverse ? n - 1 - i : i);
        command(drop, key, key);
        command(probe, key, 0);
        command(probe, key + 1, key + 1);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "remaining odd keys");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = base + 2 * (reverse ? i : n - 1 - i) + 1;
        command(drop, key, key);
    }
    finish_trace();
}

/* Move every key from one side of the sign boundary to the other.
   Check both old and new keys as the tree splits and merges. */
static void rekey(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    uint32_t base = UINT32_C(1) << 31;
    for (unsigned i = 1; i <= n; ++i) command(add, base - i, 0);
    for (unsigned i = 1; i <= n; ++i) {
        unsigned step = reverse ? n + 1 - i : i;
        command(drop, base - step, base - step);
        command(add, base + step, 0);
        command(drop, base - step, 0);
        command(add, base + step, base + step);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "moved key count");
    for (unsigned i = 1; i <= n; ++i) command(drop, base + i, base + i);
    finish_trace();
}

/* Alternate between the ends as keys move into the gaps between
   their neighbors. Adjacent pairs become consecutive, but no key
   changes rank. Drain them in order after checking the separators. */
static void close_gaps(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) command(add, 3 * i, 0);
    for (unsigned i = 0; i < n; ++i) {
        unsigned rank = i % 2 ? n - i / 2 : 1 + i / 2;
        if (reverse) rank = n + 1 - rank;
        uint32_t old = 3 * rank, key = rank % 2 ? old + 1 : old - 1;
        command(drop, old, old);
        command(add, key, 0);
        command(probe, old, 0);
        command(probe, key, key);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "gap count");
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t key = i % 2 ? 3 * i + 1 : 3 * i - 1;
        command(drop, key, key);
    }
    finish_trace();
}

/* Take alternating ends of the original interval and insert the
   replacements in descending order above it. This moves the insertion
   point through the tree while keeping the number of live keys fixed. */
static void transplant(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) command(add, i, 0);
    for (unsigned i = 0; i < n; ++i) {
        uint32_t old = i % 2 ? n - i / 2 : 1 + i / 2;
        if (reverse) old = n + 1 - old;
        uint32_t key = 2 * n - i;
        command(drop, old, old);
        command(add, key, 0);
        command(probe, old, 0);
        command(probe, key, key);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "transplant count");
    for (unsigned i = 1; i <= n; ++i) command(drop, n + i, n + i);
    finish_trace();
}

/* Move the even keys into odd slots in reverse rank order. Deletion
   and insertion cross at the middle of the tree in both directions. */
static void reflect(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) command(add, 2 * i, 0);
    for (unsigned i = 1; i <= n; ++i) {
        uint32_t old = 2 * (reverse ? n + 1 - i : i);
        uint32_t key = 2 * n + 1 - old;
        command(drop, old, old);
        command(add, key, 0);
        command(probe, key, key);
        command(probe, old, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "reflected count");
    for (unsigned i = n; i; --i) command(drop, 2 * i - 1, 2 * i - 1);
    finish_trace();
}

/* Insert an adjacent key before deleting the original. Alternate
   predecessor and successor replacements so each split or merge
   has to preserve the key immediately across the deleted boundary. */
static void sidestep(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) command(add, 3 * i, 0);
    for (unsigned j = 1; j <= n; ++j) {
        unsigned i = reverse ? n + 1 - j : j;
        uint32_t old = 3 * i, key = old - 1 + 2 * (i % 2);
        command(add, key, 0);
        command(probe, old, old);
        command(drop, old, old);
        command(probe, key, key);
        command(drop, old, 0);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "adjacent replacements");
    for (unsigned i = n; i; --i) {
        uint32_t key = 3 * i - 1 + 2 * (i % 2);
        command(drop, key, key);
    }
    finish_trace();
}

/* Drain pairs of adjacent keys from opposite ends. Reinsert the
   upper half of each pair while the lower half remains absent. */
static void paired_edges(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    for (unsigned i = 1; i <= n; ++i) {
        command(add, 4 * i, 0);
        command(add, 4 * i + 1, 0);
    }
    for (unsigned j = 0; j < n; ++j) {
        unsigned i = (j % 2 == (unsigned)reverse) ? 1 + j / 2 : n - j / 2;
        uint32_t key = 4 * i;
        command(drop, key + 1, key + 1);
        command(drop, key, key);
        command(add, key + 1, 0);
        command(probe, key, 0);
        command(probe, key + 1, key + 1);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "surviving odd keys");
    for (unsigned i = 1; i <= n; ++i) command(drop, 4 * i + 1, 4 * i + 1);
    finish_trace();
}

/* Exchange keys on opposite sides of the unsigned midpoint, moving
   alternately from the inner and outer edges. Repeat each removal. */
static void cross_sign(unsigned n, int reverse) {
    words = used = 0;
    root = alloc_node();
    const uint32_t middle = UINT32_C(1) << 31;
    for (unsigned i = 0; i < n; ++i)
        command(add, reverse ? middle + i : middle - i - 1, 0);
    for (unsigned j = 0; j < n; ++j) {
        unsigned i = j % 2 ? n - 1 - j / 2 : j / 2;
        uint32_t from = reverse ? middle + i : middle - i - 1;
        uint32_t to = ~from;
        command(add, to, 0);
        command(drop, from, from);
        command(drop, from, 0);
        command(add, to, to);
    }
    int height = 0;
    check(validate(root, 0, UINT32_MAX, 1, &height) == n, "exchanged half");
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = reverse ? middle - i - 1 : middle + i;
        command(probe, ~key, 0);
        command(drop, key, key);
    }
    finish_trace();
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
    complete(found, sizeof found);
    const uint32_t sizes[] = {1, 7, 8, 14, 15, 16, 17, 31, 32, 127, 128, 129, 1024, 4096, 8192};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i)
        for (unsigned mode = 0; mode < 3; ++mode) trace(sizes[i], mode);
    const unsigned domains[] = {15, 16, 17, 31, 32, 33, 127, 128, 129, 255, 256, 257,
                                511, 512, 513, 1024};
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i)
        for (unsigned mode = 0; mode < 4; ++mode) churn(domains[i], mode);
    for (unsigned n = 1; n <= 2 * max + 2; ++n) separators(n);
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i)
        if (domains[i] > 2 * max + 2) separators(domains[i]);
    for (unsigned n = 4095; n <= 4097; ++n) separators(n);
    for (unsigned n = 8191; n <= 8193; ++n) separators(n);
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        slide(domains[i], 0);
        slide(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i)
        for (unsigned rotation = 0; rotation < 8; ++rotation)
            exchange(domains[i], rotation);
    for (unsigned n = max; n <= 2 * max + 1; ++n) {
        for (unsigned width = 1; width <= 2; ++width) {
            holes(n, 0, width);
            holes(n, 1, width);
        }
    }
    for (unsigned n = max; n <= 2 * max + 1; ++n) {
        alternating(n, 0);
        alternating(n, 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i)
        for (unsigned first = 0; first < 4; ++first) bands(domains[i], first);
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i)
        for (unsigned phase = 0; phase < 4; ++phase) replace_half(domains[i], phase);
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        hollow(domains[i], 0);
        hollow(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        migrate(domains[i], 0);
        migrate(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        extremes(domains[i], 0);
        extremes(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        reopen(domains[i], 0);
        reopen(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        twins(domains[i], 0);
        twins(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        scatter(domains[i], 0);
        scatter(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        interleave(domains[i], 0);
        interleave(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        shift_high(domains[i], 0);
        shift_high(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        cross_midpoint(domains[i], 0);
        cross_midpoint(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        fill_centers(domains[i], 0);
        fill_centers(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        slide_one(domains[i], 0);
        slide_one(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        mirror_keys(domains[i], 0);
        mirror_keys(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        squeeze(domains[i], 0);
        squeeze(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        spread(domains[i], 0);
        spread(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        slide_pair(domains[i], 0);
        slide_pair(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        fold_pairs(domains[i], 0);
        fold_pairs(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        widen_gaps(domains[i], 0);
        widen_gaps(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        toggle_high(domains[i], 0);
        toggle_high(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        fill_neighbors(domains[i], 0);
        fill_neighbors(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        stagger(domains[i], 0);
        stagger(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        interpose(domains[i], 0);
        interpose(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        rekey(domains[i], 0);
        rekey(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        close_gaps(domains[i], 0);
        close_gaps(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        transplant(domains[i], 0);
        transplant(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        reflect(domains[i], 0);
        reflect(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        sidestep(domains[i], 0);
        sidestep(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        paired_edges(domains[i], 0);
        paired_edges(domains[i], 1);
    }
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        cross_sign(domains[i], 0);
        cross_sign(domains[i], 1);
    }
    finish_cases();
}
