#include "stats.h"
#include "totals.h"
#include <assert.h>
#include <pthread.h>
#include <string.h>

static uint64_t add(const uint8_t *bytes, size_t len, uint64_t seed) {
    for (size_t i = 0; i < len; ++i) seed += bytes[i];
    return seed;
}

static uint64_t subtract(const uint8_t *bytes, size_t len, uint64_t seed) {
    for (size_t i = 0; i < len; ++i) seed -= bytes[i];
    return seed;
}

static void *worker(void *input) {
    const uint64_t id = *(const uint64_t *)input;
    uint8_t data[65], out[65];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = (uint8_t)(id + 31 * i);
    for (uint64_t trial = 0; trial < 16384; ++trial) {
        const uint64_t seed = id << 60 | trial;
        const size_t n = trial % 65, cap = 64 - n;
        struct Totals record = { 0, UINT64_MAX };
        uint64_t expected = seed;
        for (size_t i = 0; i < n; ++i) expected += data[i] ^ 0x5a;
        assert(summarize(data, n, &record, seed) == expected);
        assert(record.total == expected && record.count == n);
        assert(mix(seed) == (seed ^ 0x5a));

        uint64_t (*hook)(const uint8_t *, size_t, uint64_t) =
            (trial + id) % 2 ? add : subtract;
        assert(call_hook(hook, data, n, seed) == (hook(data, n, seed) ^ 0x5a));

        memset(out, 0xa5, sizeof out);
        const size_t written = n < cap ? n : cap;
        assert(transform(data, n, out, cap, seed, id) == written);
        for (size_t i = 0; i < written; ++i)
            assert(out[i] == (uint8_t)((data[i] ^ seed) + id));
        assert(out[written] == 0xa5);
        assert(widen(-99, -513, -65537, INT64_MIN, true, UINT64_MAX) == -99);
    }
    struct Totals result = { 1, 2 };
    assert(summarize(data, sizeof data, &result, 17) == 0);
    assert(result.total == 1 && result.count == 2);
    assert(call_hook(add, data, sizeof data, 17) == 0);
    assert(transform(data, sizeof data, out, sizeof out, id, id) == 0);
    assert(widen(-99, -513, -65537, INT64_MIN, false, UINT64_MAX) == 0);
    return input;
}

int main(void) {
    pthread_t threads[4];
    uint64_t ids[] = { 0, 1, 2, 3 };
    for (size_t i = 0; i < 4; ++i)
        assert(pthread_create(&threads[i], NULL, worker, &ids[i]) == 0);
    for (size_t i = 0; i < 4; ++i) {
        void *returned = NULL;
        assert(pthread_join(threads[i], &returned) == 0);
        assert(returned == &ids[i]);
    }
    return 0;
}
