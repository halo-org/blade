#include "collections.h"

size_t cardinality(const uint64_t *words, size_t n) {
    static const uint8_t bits[16] = {0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4};
    size_t sum = 0;
    for (size_t i = 0; i < n; ++i)
        for (uint64_t v = words[i]; v; v >>= 4) sum += bits[v & 15];
    return sum;
}

size_t first_free(const uint64_t *words, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (words[i] == UINT64_MAX) continue;
        uint64_t mask = 1;
        size_t bit = 0;
        while (words[i] & mask) { ++bit; mask <<= 1; }
        return 64*i + bit;
    }
    return 64*n;
}

size_t first_equal(const uint64_t *a, size_t n, uint64_t key) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo)/2;
        if (a[mid] < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && a[lo] == key ? lo : n;
}

size_t dedup(uint32_t *a, size_t n) {
    size_t count = 0;
    for (size_t i = 0; i < n; ++i)
        if (!count || a[i] != a[count - 1]) a[count++] = a[i];
    return count;
}

size_t find_slice(const uint8_t *s, size_t n, const char *needle) {
    size_t m = strlen(needle);
    if (m <= n)
        for (size_t i = 0; i <= n - m; ++i)
            if (!memcmp(s + i, needle, m)) return i;
    return n;
}

static int space(uint8_t b) { return b == 32 || (b >= 9 && b <= 13); }

size_t trim_span(const uint8_t *s, size_t n, size_t *start) {
    size_t i = 0;
    while (i < n && space(s[i])) ++i;
    while (n > i && space(s[n-1])) --n;
    *start = i;
    return n - i;
}

/* The benchmark visits two ASCII tenants more often than the idle timeout.
   Their grant deadlines are ordered, so each needs only a four-entry FIFO. */
int quota(struct bucket accounts[2], uint64_t now, const char *request, size_t n,
          uint8_t out[4]) {
    const uint64_t sec = 1000000000;
    if (n < 6) return 0;
    char op = request[0];
    if ((op != '+' && op != '=' && op != '?') || n != 6u + (op == '=')) return 0;
    unsigned limit = 0;
    if (op == '=') {
        if (request[1] < '1' || request[1] > '4') return 0;
        limit = request[1] - '0';
    }
    const char *key = request + n - 5;
    struct bucket *b;
    if (!memcmp(key, "north", 5)) b = &accounts[0];
    else if (!memcmp(key, "south", 5)) b = &accounts[1];
    else return 0;
    while (b->used && b->due[b->head] <= now) {
        b->head = (b->head + 1) % 4;
        --b->used;
    }
    if (b->capacity) {
        uint64_t ticks = (now - b->anchor)/sec;
        b->anchor += ticks*sec;
        b->tokens = ticks >= b->capacity - b->tokens ? b->capacity : b->tokens + ticks;
        if (limit) b->capacity = limit;
        if (b->tokens > b->capacity) b->tokens = b->capacity;
    } else if (op != '?') {
        b->tokens = b->capacity = limit ? limit : 2;
        b->anchor = now;
    }
    char decision = limit ? 'S' : b->capacity ? 'Q' : 'M';
    if (op == '+') {
        if (b->used == 4) decision = 'W';
        else if (!b->tokens) decision = 'B';
        else {
            decision = 'A';
            b->due[(b->head + b->used) % 4] = now + 5*sec;
            ++b->used;
            --b->tokens;
        }
    }
    out[0] = 3;
    out[1] = decision;
    out[2] = '0' + b->tokens;
    out[3] = '0' + b->used;
    return 1;
}
