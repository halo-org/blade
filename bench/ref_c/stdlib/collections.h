#ifndef STDLIB_COLLECTIONS_H
#define STDLIB_COLLECTIONS_H

#include "reference.h"

struct entry { uint64_t key, value; };
struct leaf { struct entry rows[16]; size_t size; };
struct tree { struct leaf pool[16]; uint8_t order[16]; size_t leaves, size; };
void tree_init(struct tree *t);
int tree_insert(struct tree *t, struct entry row);
int tree_remove(struct tree *t, uint64_t key);
int tree_find(const struct tree *t, uint64_t key, struct entry *row);
int tree_lower_bound(const struct tree *t, uint64_t key, struct entry *row);
size_t tree_range(const struct tree *t, uint64_t lo, uint64_t hi, struct entry *out, size_t cap);

struct byte_ring { uint8_t *data; size_t cap, head, size; };
int ring_push(struct byte_ring *q, uint8_t x);
int ring_peek(const struct byte_ring *q, size_t index);
int ring_pop(struct byte_ring *q);
int ring_write(struct byte_ring *q, const uint8_t *s, size_t n);
int ring_read(struct byte_ring *q, uint8_t *dst, size_t n);

struct alarm { uint64_t handle, due, tag; };
struct timers {
    struct alarm events[64];
    uint8_t order[64], position[64];
    size_t size;
    uint64_t serial;
};
void timers_init(struct timers *q);
uint64_t schedule(struct timers *q, uint64_t due, uint64_t tag);
int cancel_timer(struct timers *q, uint64_t handle);
int pop_due(struct timers *q, uint64_t now, uint64_t *tag);

unsigned slab_alloc(uint64_t *mask);
int slab_free(uint64_t *mask, unsigned page);

struct word_ring { uint64_t data[64]; unsigned head, size; };
int word_push(struct word_ring *q, uint64_t value);
uint64_t word_at(const struct word_ring *q, unsigned index);
int word_pop(struct word_ring *q, uint64_t *value);

struct word_map { uint64_t keys[4096], values[4096], state[4096]; };
int word_put(struct word_map *m, uint64_t key, uint64_t value);
int word_get(const struct word_map *m, uint64_t key, uint64_t *value);
int word_delete(struct word_map *m, uint64_t key);
uint64_t filter_sum(const uint32_t *data, size_t n, uint32_t limit, uint64_t total);
uint64_t zip_sum(const uint32_t *xs, const uint32_t *ys, size_t n, uint64_t sum);
size_t partition_below(uint32_t *xs, size_t n, uint32_t limit);

size_t cardinality(const uint64_t *words, size_t n);
size_t first_free(const uint64_t *words, size_t n);
size_t first_equal(const uint64_t *a, size_t n, uint64_t key);
size_t dedup(uint32_t *a, size_t n);
size_t find_slice(const uint8_t *s, size_t n, const char *needle);
size_t trim_span(const uint8_t *s, size_t n, size_t *start);

struct bucket {
    uint64_t anchor, due[4];
    unsigned capacity, tokens, used, head;
};
int quota(struct bucket accounts[2], uint64_t now, const char *request, size_t n,
          uint8_t out[4]);
#endif
