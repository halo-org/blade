#include "probes.h"

/* Keep the live entries contiguous. No probe sequence or deleted slots. */
static size_t position(const struct dictionary *d, uint64_t key) {
    for (size_t i = 0; i < d->size; ++i)
        if (d->key[i] == key) return i;
    return d->size;
}

int dict_get(const struct dictionary *d, uint64_t key, uint64_t *out) {
    size_t i = position(d, key);
    *out = i < d->size ? d->value[i] : 0;
    return i < d->size;
}

int dict_put(struct dictionary *d, uint64_t key, uint64_t value) {
    size_t i = position(d, key);
    if (i == d->capacity) return 0;
    if (i == d->size) ++d->size;
    d->key[i] = key;
    d->value[i] = value;
    return 1;
}

int dict_delete(struct dictionary *d, uint64_t key) {
    size_t i = position(d, key);
    if (i == d->size) return 0;
    --d->size;
    d->key[i] = d->key[d->size];
    d->value[i] = d->value[d->size];
    return 1;
}
