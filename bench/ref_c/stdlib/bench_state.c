#define _POSIX_C_SOURCE 200809L
#include "state.h"
#include "../timer.h"

static void capabilities(const uint8_t payload[256]) {
    static const uint8_t seed[] = "0123456789abcdef0123456789abcdef";
    EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, seed, 32);
    uint8_t bytes[32], text[484], out[256];
    size_t n = 32;
    check(key && EVP_PKEY_get_raw_public_key(key, bytes, &n) == 1 && n == 32, "token key");
    EVP_PKEY *pub = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, bytes, n);
    check(pub != NULL, "token public key");
    uint64_t hash = 1, start = now_ns();
    for (unsigned i = 0; i < 2; ++i) {
        check(issue(key, i, payload, text), "issue");
        check(verify(pub, i, i+1, text, out) == (i == 0), "expiry");
        if (i) check(!out[i], "expired payload");
        hash = fold(hash, (uint8_t)(text[i] + out[i]));
    }
    measure("token", 2, start, hash, 0x14691000115b903);
    check(verify(pub, 1, 1, text, out) && !memcmp(out, payload, 256), "token round trip");
    check(!verify(pub, 0, 1, text, out), "token audience");
    text[80] = text[80] == 'A' ? 'B' : 'A';
    check(!verify(pub, 1, 1, text, out), "token signature");
    EVP_PKEY_free(pub);
    EVP_PKEY_free(key);
}

static uint64_t trace(const uint8_t payload[32]) {
    uint8_t buf[257];
    struct byte_ring q = {buf, sizeof buf, 0, 0};
    struct trace_event event = {.kind = 1};
    memcpy(event.data, payload, 32);
    uint64_t hash = 1;
    for (unsigned i = 0; i < 16384; ++i) {
        event.sequence = event.time = event.actor = i;
        check(record_event(&q, &event), "trace record");
        hash = fold(hash, trace_digest(&q));
        struct trace_event read;
        check(pop_event(&q, i, &read) && read.sequence == i, "trace read");
        hash = fold(hash, read.actor + read.data[i % 32]);
    }
    return hash;
}

static uint64_t quorum(void) {
    uint64_t hash = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        struct node a = {.id = 1}, b = {.id = 2};
        check(timeout_node(&a), "election");
        receive(&a, receive(&b, request(&a, 2)));
        for (unsigned j = 0; j < 32; ++j) {
            check(propose(&a, i+j), "proposal");
            receive(&a, receive(&b, request(&a, 2)));
        }
        check(a.commit == 32 && b.used == 32, "replication");
        hash = fold(hash, b.log[31].value);
    }
    return hash;
}

void bench_state(void) {
    uint8_t payload[256];
    for (unsigned i = 0; i < sizeof payload; ++i) payload[i] = 32 + i%95;
    for (unsigned i = 0; i < 4; ++i) memcpy(payload + 31 + 64*i, "\xe2\x82\xac", 3);
    capabilities(payload);
    uint64_t start = now_ns();
    measure("trace", 16384, start, trace(payload), 0x1dd844cfb55a019);
    start = now_ns();
    measure("consensus", 2048*32, start, quorum(), 0xda529dfbcbae9801);
}
