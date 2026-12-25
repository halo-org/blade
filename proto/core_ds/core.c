#define _DEFAULT_SOURCE
#include "core.h"
#include <string.h>
#include <sys/mman.h>

_Static_assert(sizeof(size_t) >= 8, "64-bit capacities required");

Status arena_fixed(Arena *a, void *storage, size_t bytes) {
    if (bytes && !storage) return DS_INVALID;
    *a = (Arena){storage, 0, bytes, false};
    return DS_OK;
}

Status arena_map(Arena *a, size_t bytes) {
    if (!bytes) return DS_INVALID;
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return DS_OS_ERROR;
    *a = (Arena){p, 0, bytes, true};
    return DS_OK;
}

size_t arena_remaining(const Arena *a) {
    return a->capacity - a->used;
}

Status arena_alloc(Arena *a, size_t n, size_t alignment, void **out) {
    if (!n || !alignment || (alignment & (alignment - 1))) return DS_INVALID;
    uintptr_t addr = (uintptr_t)a->base + a->used;
    size_t pad = -addr & (alignment - 1);
    size_t left = arena_remaining(a);
    if (pad > left || n > left - pad) return DS_OOM;
    *out = a->base + a->used + pad;
    a->used += pad + n;
    return DS_OK;
}

void arena_reset(Arena *a) {
    a->used = 0;
}

Status arena_drop(Arena *a) {
    if (a->mapped && munmap(a->base, a->capacity)) return DS_OS_ERROR;
    *a = (Arena){0};
    return DS_OK;
}

Status pool_init(Pool *p, void *storage, size_t bytes, size_t stride, uint32_t capacity) {
    if (!stride || (capacity && !storage) || capacity > bytes / stride) return DS_INVALID;
    *p = (Pool){storage, stride, 0, capacity};
    return DS_OK;
}

static uint32_t append(Pool *p, const void *item) {
    uint32_t id = p->len++;
    memmove(p->base + id * p->stride, item, p->stride);
    return id;
}

Status pool_push(Pool *p, const void *item, uint32_t *id) {
    if (p->len == p->capacity) return DS_OOM;
    *id = append(p, item);
    return DS_OK;
}

Status pool_pop(Pool *p) {
    if (!p->len) return DS_NOT_FOUND;
    --p->len;
    return DS_OK;
}

const void *pool_get(const Pool *p, uint32_t id) {
    return id < p->len ? p->base + id * p->stride : NULL;
}

Status map_init(Map *m, Slot *slots, uint32_t capacity) {
    if (!slots || !capacity || (capacity & (capacity - 1))) return DS_INVALID;
    memset(slots, 0, sizeof *slots * capacity);
    *m = (Map){slots, 0, capacity};
    return DS_OK;
}

uint32_t map_home(const Map *m, uint64_t key) {
    key = (key ^ (key >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    key = (key ^ (key >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (uint32_t)(key ^ (key >> 31)) & (m->capacity - 1);
}

typedef struct {
    uint32_t index;
    bool found;
} Probe;

/* Remember the first reusable slot, but look past tombstones for updates. */
static Probe probe(const Map *m, uint64_t key) {
    uint32_t index = map_home(m, key), free_slot = UINT32_MAX;
    for (uint32_t i = 0; i < MAP_PROBES && i < m->capacity; ++i) {
        const Slot *s = &m->slots[index];
        if (s->state == LIVE) {
            if (s->key == key) return (Probe){index, true};
        } else {
            if (free_slot == UINT32_MAX) free_slot = index;
            if (s->state == EMPTY) break;
        }
        index = (index + 1) & (m->capacity - 1);
    }
    return (Probe){free_slot, false};
}

static Status vacancy(const Map *m, Probe p) {
    if (p.index != UINT32_MAX) return DS_OK;
    return m->len == m->capacity ? DS_OOM : DS_PROBE_LIMIT;
}

static void put_at(Map *m, Probe p, uint64_t key, uint32_t value) {
    m->slots[p.index] = (Slot){key, value, LIVE};
    if (!p.found) ++m->len;
}

Status map_put(Map *m, uint64_t key, uint32_t value) {
    Probe p = probe(m, key);
    Status status = vacancy(m, p);
    if (status == DS_OK) put_at(m, p, key, value);
    return status;
}

Status map_get(const Map *m, uint64_t key, uint32_t *value) {
    Probe p = probe(m, key);
    if (!p.found) return DS_NOT_FOUND;
    *value = m->slots[p.index].value;
    return DS_OK;
}

Status map_remove(Map *m, uint64_t key) {
    Probe p = probe(m, key);
    if (!p.found) return DS_NOT_FOUND;
    m->slots[p.index].state = DELETED;
    --m->len;
    return DS_OK;
}

const Slot *map_next(const Map *m, uint32_t *cursor) {
    while (*cursor < m->capacity) {
        const Slot *s = &m->slots[(*cursor)++];
        if (s->state == LIVE) return s;
    }
    return NULL;
}

/* Fingerprints select a chain, never decide equality. */
static uint64_t fingerprint(const char *bytes, uint32_t n) {
    uint64_t h = 0;
    for (uint32_t i = 0; i < n; ++i) h = 31 * h + (unsigned char)bytes[i];
    return h;
}

Status interner_init(Interner *t, Arena *a, Slot *slots, uint32_t slot_count,
                     Symbol *symbols, uint32_t symbol_count) {
    Pool p;
    size_t bytes = sizeof *symbols * symbol_count;
    Status status = pool_init(&p, symbols, bytes, sizeof *symbols, symbol_count);
    if (status != DS_OK) return status;
    status = map_init(&t->heads, slots, slot_count);
    if (status != DS_OK) return status;
    t->symbols = p;
    t->arena = a;
    return DS_OK;
}

const Symbol *resolve(const Interner *t, uint32_t id) {
    return pool_get(&t->symbols, id);
}

Status intern(Interner *t, const char *bytes, uint32_t n, uint32_t *id) {
    if (!bytes && n) return DS_INVALID;
    uint64_t key = fingerprint(bytes, n);
    Probe p = probe(&t->heads, key);
    Status status = vacancy(&t->heads, p);
    if (status != DS_OK) return status;
    uint32_t head = p.found ? t->heads.slots[p.index].value : UINT32_MAX;
    for (uint32_t i = head; i != UINT32_MAX;) {
        const Symbol *s = resolve(t, i);
        if (s->len == n && (!n || !memcmp(s->text, bytes, n))) {
            *id = i;
            return DS_OK;
        }
        i = s->prev;
    }
    /* Check all capacities before committing any of the three writes. */
    if (t->symbols.len == t->symbols.capacity) return DS_OOM;
    void *copy;
    status = arena_alloc(t->arena, (size_t)n + 1, 1, &copy);
    if (status != DS_OK) return status;
    if (n) memmove(copy, bytes, n);
    ((char *)copy)[n] = 0;
    Symbol s = {copy, n, head};
    *id = append(&t->symbols, &s);
    put_at(&t->heads, p, key, *id);
    return DS_OK;
}
