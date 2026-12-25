#ifndef BLADE_CORE_DS_H
#define BLADE_CORE_DS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Contracts use old(x) for entry state and [a,b) for half-open ranges.
   Requires: nonnull object/output parameters, mutually disjoint writable
   storage and valid input spans. Init takes a fresh object; borrowed buffers
   outlive it. Mutators require and preserve Inv. On failure both the object
   and output arguments are unchanged. No implicit growth or allocation. */
typedef enum {
    DS_OK, DS_INVALID, DS_OOM, DS_NOT_FOUND, DS_PROBE_LIMIT, DS_OS_ERROR
} Status;

/* Inv: used <= capacity; [base,base+capacity) is exclusively held and
   writable. mapped iff this arena owns a live mapping. Never copy owners. */
typedef struct {
    unsigned char *base;
    size_t used, capacity;
    bool mapped;
} Arena;

/* Ensures used = 0, capacity = bytes. Only arena_map requests OS memory. */
Status arena_fixed(Arena *a, void *storage, size_t bytes);
Status arena_map(Arena *a, size_t bytes);
size_t arena_remaining(const Arena *a); /* = capacity - used */
/* n > 0, alignment a power of two; otherwise DS_INVALID.
   pad = -(address(base) + old(used)) mod alignment.
   DS_OK iff pad + n <= old(remaining) in mathematical integers.
   Ensures out = base + old(used) + pad; used = old(used) + pad + n.
   All earlier allocations remain unchanged. O(1), no individual free. */
Status arena_alloc(Arena *a, size_t n, size_t alignment, void **out);
/* Requires no live borrowers. Reset invalidates all allocations, keeping
   capacity. Drop also releases an owned mapping and clears the arena. */
void arena_reset(Arena *a);
Status arena_drop(Arena *a);

/* Inv: stride > 0, len <= capacity, storage bytes >= capacity * stride.
   Live IDs are exactly [0,len); address(i) = base + i * stride. */
typedef struct {
    unsigned char *base;
    size_t stride;
    uint32_t len, capacity;
} Pool;

Status pool_init(Pool *p, void *storage, size_t bytes, size_t stride, uint32_t capacity);
/* Requires stride readable bytes. DS_OOM iff len = capacity. On success
   id = old(len); len = id + 1; element(id) = old(*item), prefix unchanged. */
Status pool_push(Pool *p, const void *item, uint32_t *id);
/* Pop invalidates only the last ID and makes it reusable. Empty -> DS_NOT_FOUND. */
Status pool_pop(Pool *p);
const void *pool_get(const Pool *p, uint32_t id); /* NULL iff id >= len */

/* Inv: capacity is a nonzero power of two. len = count(LIVE) <= capacity.
   For each LIVE slot with key k, exactly one copy exists in its probe window
   (home(k) + i) mod capacity, i in [0,min(capacity,MAP_PROBES)). All earlier
   probes are LIVE or DELETED. The abstract map is the set of LIVE pairs. */
enum { MAP_PROBES = 64 };
enum { EMPTY, LIVE, DELETED };
typedef struct {
    uint64_t key;
    uint32_t value;
    uint8_t state;
} Slot;
typedef struct {
    Slot *slots;
    uint32_t len, capacity;
} Map;

/* Requires storage for capacity slots. Ensures len = 0. */
Status map_init(Map *m, Slot *slots, uint32_t capacity);
uint32_t map_home(const Map *m, uint64_t key);
/* Bounded linear probing: at most MAP_PROBES slot reads per lookup.
   Put replaces an existing value even at capacity. For an absent key,
   DS_OOM iff len = capacity; DS_PROBE_LIMIT iff free slots exist but none
   in the window. Success: M' = M[key := value]. No eviction. */
Status map_put(Map *m, uint64_t key, uint32_t value);
/* Missing key -> DS_NOT_FOUND. Get returns M[key]; remove ensures M' = M \ {key}. */
Status map_get(const Map *m, uint64_t key, uint32_t *value);
Status map_remove(Map *m, uint64_t key);
/* Start cursor = 0, no mutation. Yields each LIVE slot once, in ascending
   physical order (deterministic for equal operation histories), then NULL. */
const Slot *map_next(const Map *m, uint32_t *cursor);

/* Inv: records form a dense pool of unique byte strings, each with an
   extra trailing NUL. The map indexes the newest ID for each fingerprint.
   Following prev visits exactly the IDs sharing that fingerprint, in
   strictly decreasing order, terminated by UINT32_MAX. */
typedef struct {
    const char *text;
    uint32_t len, prev;
} Symbol;
typedef struct {
    Arena *arena;
    Map heads;
    Pool symbols;
} Interner;

/* Borrows all storage. Nonoverlapping allocations in the same arena are OK;
   no reset or drop while symbols or returned spans are live. */
Status interner_init(Interner *t, Arena *a, Slot *slots, uint32_t slot_count,
                     Symbol *symbols, uint32_t symbol_count);
/* Intern equality is byte-for-byte including embedded NULs. An existing
   string returns its old ID with zero capacity cost. Otherwise on success
   id = old(symbols.len), symbols.len increases by 1, remaining decreases by
   n+1 and heads.len increases iff the fingerprint is new. No partial insert.
   At most symbols.len string comparisons of up to n bytes each in the worst
   case of a single shared fingerprint. Only the integer map is O(1). */
Status intern(Interner *t, const char *bytes, uint32_t n, uint32_t *id);
const Symbol *resolve(const Interner *t, uint32_t id); /* NULL iff not live */

#endif
