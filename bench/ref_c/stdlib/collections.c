#include "collections.h"

/* Two-level B+ tree. The active prefix of order is sorted by each leaf's
   first key. Its remaining slots form the free list. */
void tree_init(struct tree *t) {
    memset(t, 0, sizeof *t);
    t->leaves = 1;
    for (unsigned i = 0; i < 16; ++i) t->order[i] = i;
}

static size_t child(const struct tree *t, uint64_t key) {
    size_t lo = 1, hi = t->leaves;
    while (lo < hi) {
        size_t mid = (lo + hi)/2;
        if (t->pool[t->order[mid]].rows[0].key <= key) lo = mid + 1;
        else hi = mid;
    }
    return lo - 1;
}

static size_t lower(const struct leaf *node, uint64_t key) {
    size_t lo = 0, hi = node->size;
    while (lo < hi) {
        size_t mid = (lo + hi)/2;
        if (node->rows[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int tree_lower_bound(const struct tree *t, uint64_t key, struct entry *row) {
    size_t slot = child(t, key);
    const struct leaf *node = &t->pool[t->order[slot]];
    size_t i = lower(node, key);
    if (i == node->size) {
        if (++slot == t->leaves) return 0;
        node = &t->pool[t->order[slot]];
        i = 0;
    }
    *row = node->rows[i];
    return 1;
}

int tree_find(const struct tree *t, uint64_t key, struct entry *row) {
    if (tree_lower_bound(t, key, row) && row->key == key) return 1;
    *row = (struct entry){0, 0};
    return 0;
}

size_t tree_range(const struct tree *t, uint64_t lo, uint64_t hi, struct entry *out, size_t cap) {
    size_t slot = child(t, lo), used = 0;
    size_t first = lower(&t->pool[t->order[slot]], lo);
    for (; slot < t->leaves; ++slot) {
        const struct leaf *node = &t->pool[t->order[slot]];
        for (size_t i = first; i < node->size; ++i) {
            if (used == cap || node->rows[i].key > hi) return used;
            out[used++] = node->rows[i];
        }
        first = 0;
    }
    return used;
}

static void insert_at(struct leaf *node, size_t i, struct entry row) {
    memmove(node->rows + i + 1, node->rows + i, (node->size - i)*sizeof row);
    node->rows[i] = row;
    ++node->size;
}

static void remove_at(struct leaf *node, size_t i) {
    --node->size;
    memmove(node->rows + i, node->rows + i + 1, (node->size - i)*sizeof node->rows[0]);
}

int tree_insert(struct tree *t, struct entry row) {
    size_t slot = child(t, row.key);
    struct leaf *node = &t->pool[t->order[slot]];
    size_t i = lower(node, row.key);
    if (i < node->size && node->rows[i].key == row.key) {
        node->rows[i] = row;
        return 1;
    }
    if (t->size == 128) return 0;
    insert_at(node, i, row);
    if (node->size == 16) {
        /* At least eight keys per leaf, so 128 keys need at most 16 leaves. */
        uint8_t free_slot = t->order[t->leaves];
        struct leaf *next = &t->pool[free_slot];
        memcpy(next->rows, node->rows + 8, 8*sizeof row);
        next->size = node->size = 8;
        memmove(t->order + slot + 2, t->order + slot + 1, t->leaves - slot - 1);
        t->order[slot+1] = free_slot;
        ++t->leaves;
    }
    ++t->size;
    return 1;
}

int tree_remove(struct tree *t, uint64_t key) {
    size_t slot = child(t, key);
    struct leaf *node = &t->pool[t->order[slot]];
    size_t i = lower(node, key);
    if (i == node->size || node->rows[i].key != key) return 0;
    remove_at(node, i);
    --t->size;
    if (node->size >= 8 || t->leaves == 1) return 1;
    if (slot) --slot;
    struct leaf *left = &t->pool[t->order[slot]], *right = &t->pool[t->order[slot+1]];
    if (left->size + right->size < 16) {
        memcpy(left->rows + left->size, right->rows, right->size*sizeof right->rows[0]);
        left->size += right->size;
        uint8_t freed = t->order[slot+1];
        memmove(t->order + slot + 1, t->order + slot + 2, t->leaves - slot - 2);
        t->order[--t->leaves] = freed;
    } else if (left->size < 8) {
        insert_at(left, left->size, right->rows[0]);
        remove_at(right, 0);
    } else insert_at(right, 0, left->rows[--left->size]);
    return 1;
}

int ring_push(struct byte_ring *q, uint8_t x) {
    if (q->size == q->cap) return 0;
    q->data[(q->head + q->size) % q->cap] = x;
    ++q->size;
    return 1;
}

int ring_peek(const struct byte_ring *q, size_t index) {
    return index < q->size ? q->data[(q->head + index) % q->cap] : -1;
}

int ring_pop(struct byte_ring *q) {
    if (!q->size) return -1;
    int value = q->data[q->head];
    if (++q->head == q->cap) q->head = 0;
    --q->size;
    return value;
}

int ring_write(struct byte_ring *q, const uint8_t *s, size_t n) {
    if (n > q->cap - q->size || !q->cap) return 0;
    size_t tail = (q->head + q->size) % q->cap;
    size_t first = n < q->cap - tail ? n : q->cap - tail;
    memcpy(q->data + tail, s, first);
    memcpy(q->data, s + first, n - first);
    q->size += n;
    return 1;
}

int ring_read(struct byte_ring *q, uint8_t *dst, size_t n) {
    if (n > q->size || !q->cap) return 0;
    size_t first = n < q->cap - q->head ? n : q->cap - q->head;
    memcpy(dst, q->data + q->head, first);
    memcpy(dst + first, q->data, n - first);
    q->head = (q->head + n) % q->cap;
    q->size -= n;
    return 1;
}

/* Stable min-heap. Positions allow cancellation by handle without a scan. */
void timers_init(struct timers *q) {
    memset(q, 0, sizeof *q);
    for (unsigned i = 0; i < 64; ++i) q->order[i] = i;
}

static int before(const struct timers *q, size_t a, size_t b) {
    struct alarm x = q->events[q->order[a]], y = q->events[q->order[b]];
    return x.due != y.due ? x.due < y.due : x.handle < y.handle;
}

static void exchange(struct timers *q, size_t a, size_t b) {
    uint8_t x = q->order[a], y = q->order[b];
    q->order[a] = y;
    q->order[b] = x;
    q->position[x] = b;
    q->position[y] = a;
}

static void restore(struct timers *q, size_t pos) {
    if (pos && before(q, pos, (pos-1)/2)) {
        do {
            exchange(q, pos, (pos-1)/2);
            pos = (pos-1)/2;
        } while (pos && before(q, pos, (pos-1)/2));
    } else {
        while (2*pos + 1 < q->size) {
            size_t child = 2*pos + 1;
            if (child + 1 < q->size && before(q, child + 1, child)) ++child;
            if (!before(q, child, pos)) break;
            exchange(q, pos, child);
            pos = child;
        }
    }
}

uint64_t schedule(struct timers *q, uint64_t due, uint64_t tag) {
    if (q->size == 64 || q->serial == UINT64_MAX >> 6) return 0;
    uint8_t slot = q->order[q->size];
    uint64_t handle = (++q->serial << 6) | slot;
    q->events[slot] = (struct alarm){handle, due, tag};
    q->position[slot] = q->size++;
    restore(q, q->size - 1);
    return handle;
}

int cancel_timer(struct timers *q, uint64_t handle) {
    uint8_t slot = handle & 63;
    if (!handle || q->events[slot].handle != handle) return 0;
    q->events[slot].handle = 0;
    size_t index = q->position[slot];
    exchange(q, index, --q->size);
    if (index < q->size) restore(q, index);
    return 1;
}

int pop_due(struct timers *q, uint64_t now, uint64_t *tag) {
    if (!q->size) return 0;
    struct alarm event = q->events[q->order[0]];
    if (event.due > now) return 0;
    *tag = event.tag;
    return cancel_timer(q, event.handle);
}

unsigned slab_alloc(uint64_t *mask) {
    if (*mask == UINT64_MAX) return 64;
    unsigned page = (unsigned)__builtin_ctzll(~*mask);
    *mask |= UINT64_C(1) << page;
    return page;
}

int slab_free(uint64_t *mask, unsigned page) {
    if (page >= 64 || !(*mask & (UINT64_C(1) << page))) return 0;
    *mask ^= UINT64_C(1) << page;
    return 1;
}

int word_push(struct word_ring *q, uint64_t value) {
    if (q->size == 64) return 0;
    q->data[(q->head + q->size) & 63] = value;
    ++q->size;
    return 1;
}

uint64_t word_at(const struct word_ring *q, unsigned index) {
    check(index < q->size, "queue index");
    return q->data[(q->head + index) % 64];
}

int word_pop(struct word_ring *q, uint64_t *value) {
    if (!q->size) return 0;
    *value = q->data[q->head];
    q->head = (q->head + 1) & 63;
    --q->size;
    return 1;
}

enum { vacant, live, deleted, slots = 4096 };

static size_t slot(const struct word_map *m, uint64_t key) {
    size_t first = slots;
    uint64_t start = key + 17*(key >> 32);
    for (size_t i = 0; i < slots; ++i) {
        size_t j = (start + i) & (slots - 1);
        if (m->state[j] == live) {
            if (m->keys[j] == key) return j;
        } else {
            if (first == slots) first = j;
            if (m->state[j] == vacant) break;
        }
    }
    return first;
}

int word_put(struct word_map *m, uint64_t key, uint64_t value) {
    size_t i = slot(m, key);
    if (i == slots) return 0;
    m->state[i] = live;
    m->keys[i] = key;
    m->values[i] = value;
    return 1;
}

int word_get(const struct word_map *m, uint64_t key, uint64_t *value) {
    size_t i = slot(m, key);
    if (i == slots || m->state[i] != live) return 0;
    *value = m->values[i];
    return 1;
}

int word_delete(struct word_map *m, uint64_t key) {
    size_t i = slot(m, key);
    if (i == slots || m->state[i] != live) return 0;
    m->state[i] = deleted;
    return 1;
}

uint64_t filter_sum(const uint32_t *data, size_t n, uint32_t limit, uint64_t total) {
    for (size_t i = 0; i < n; ++i)
        if (data[i] < limit) total += (uint32_t)(data[i]*3);
    return total;
}

uint64_t zip_sum(const uint32_t *xs, const uint32_t *ys, size_t n, uint64_t sum) {
    for (size_t i = 0; i < n; ++i) sum += (uint32_t)(xs[i]*ys[i]);
    return sum;
}

size_t partition_below(uint32_t *xs, size_t n, uint32_t limit) {
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) {
        if (xs[i] < limit) {
            uint32_t v = xs[i];
            xs[i] = xs[count];
            xs[count++] = v;
        }
    }
    return count;
}
