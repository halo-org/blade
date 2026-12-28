#include "state.h"

static void put(uint8_t *p, size_t n, uint64_t value) {
    for (size_t i = 0; i < n; ++i) p[i] = value >> (8*i);
}

static uint64_t get(const uint8_t *p, size_t n) {
    uint64_t value = 0;
    for (size_t i = 0; i < n; ++i) value |= (uint64_t)p[i] << (8*i);
    return value;
}

/* The signature covers the 16-byte domain plus the complete fixed body.
   Only the body and signature appear in the Base64 encoding. */
int issue(EVP_PKEY *key, uint64_t audience, const uint8_t data[256], uint8_t text[484]) {
    uint8_t frame[379] = "BladeCap/Ed25519";
    frame[16] = 1;
    put(frame + 17, 8, audience);
    put(frame + 25, 8, 1);
    put(frame + 33, 8, 2);
    put(frame + 57, 2, 256);
    memcpy(frame + 59, data, 256);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    size_t n = 64;
    int ok = ctx && EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1 &&
             EVP_DigestSign(ctx, frame + 315, &n, frame, 315) == 1 && n == 64;
    EVP_MD_CTX_free(ctx);
    return ok && base64_encode(frame + 16, 363, text, 484);
}

int verify(EVP_PKEY *pub, uint64_t audience, uint64_t now, const uint8_t text[484],
           uint8_t out[256]) {
    uint8_t frame[379] = "BladeCap/Ed25519";
    memset(out, 0, 256);
    if (!base64_decode(text, 484, frame + 16, 363)) return 0;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = ctx && EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, pub) == 1 &&
             EVP_DigestVerify(ctx, frame + 315, 64, frame, 315) == 1;
    EVP_MD_CTX_free(ctx);
    if (!ok || frame[16] != 1 || get(frame + 17, 8) != audience ||
        get(frame + 25, 8) > now || get(frame + 33, 8) <= now ||
        get(frame + 41, 8) || get(frame + 49, 8) || get(frame + 57, 2) != 256) return 0;
    memcpy(out, frame + 59, 256);
    return 1;
}

int record_event(struct byte_ring *q, const struct trace_event *event) {
    uint8_t wire[64];
    put(wire + 8, 8, event->sequence);
    put(wire + 16, 8, event->time);
    put(wire + 24, 4, event->actor);
    put(wire + 28, 2, event->kind);
    wire[30] = 32;
    wire[31] = 1;
    memcpy(wire + 32, event->data, 32);
    put(wire, 8, fnv1a64(wire + 8, 56));
    return ring_write(q, wire, sizeof wire);
}

uint64_t trace_digest(const struct byte_ring *q) {
    uint64_t hash = 0xcbf29ce484222325;
    size_t pos = q->head;
    for (size_t i = 0; i < q->size; ++i) {
        hash = fold(hash, q->data[pos]);
        if (++pos == q->cap) pos = 0;
    }
    return hash;
}

int pop_event(struct byte_ring *q, uint64_t next, struct trace_event *event) {
    struct byte_ring copy = *q;
    uint8_t wire[64];
    if (!ring_read(&copy, wire, sizeof wire) || wire[30] != 32 || wire[31] != 1 ||
        get(wire, 8) != fnv1a64(wire + 8, 56) || get(wire + 8, 8) != next) return 0;
    event->sequence = get(wire + 8, 8);
    event->time = get(wire + 16, 8);
    event->actor = get(wire + 24, 4);
    event->kind = get(wire + 28, 2);
    memcpy(event->data, wire + 32, 32);
    *q = copy;
    return 1;
}

/* The benchmark reaches a majority with a single peer in a cluster of three.
   Each request carries at most one entry. */
int timeout_node(struct node *r) {
    if (r->role == leader || r->term == UINT64_MAX) return 0;
    r->role = candidate;
    ++r->term;
    r->vote = r->id;
    return 1;
}

int propose(struct node *r, uint64_t value) {
    if (r->role != leader || r->used == 32) return 0;
    r->log[r->used++] = (struct log_entry){r->term, value};
    return 1;
}

static uint64_t previous(const struct node *r, uint64_t index) {
    return index ? r->log[index - 1].term : 0;
}

struct message request(const struct node *r, uint64_t peer) {
    struct message m = {0};
    if (peer < 1 || peer > 3 || peer == r->id || r->role == follower) return m;
    m.from = r->id;
    m.to = peer;
    m.term = r->term;
    if (r->role == candidate) {
        m.command = vote;
        m.index = r->used;
    } else {
        m.command = append_entry;
        m.index = r->matched[peer - 1];
        if (m.index < r->used) m.entry = r->log[m.index];
        m.commit = r->commit;
    }
    m.prev = previous(r, m.index);
    return m;
}

struct message receive(struct node *r, struct message m) {
    struct message reply = {0};
    if (m.to != r->id || m.from == r->id || m.from < 1 || m.from > 3) return reply;
    if (m.term > r->term) {
        r->term = m.term;
        r->role = follower;
        r->vote = 0;
    }
    if (m.command == vote || m.command == append_entry) {
        reply.command = m.command == vote ? voted : appended;
        reply.from = r->id;
        reply.to = m.from;
        reply.term = r->term;
        if (m.term != r->term) return reply;
        if (m.command == vote) {
            uint64_t last = previous(r, r->used);
            if ((r->vote && r->vote != m.from) || m.prev < last ||
                (m.prev == last && m.index < r->used)) return reply;
            r->vote = m.from;
        } else {
            r->role = follower;
            if (m.index > r->used || m.prev != previous(r, m.index)) return reply;
            if (m.entry.term) {
                if (m.index == 32) return reply;
                if (m.index < r->used && r->log[m.index].term != m.entry.term) {
                    if (m.index < r->commit) return reply;
                    r->used = m.index;
                }
                if (m.index == r->used) r->log[r->used++] = m.entry;
            }
            reply.index = m.index + (m.entry.term != 0);
            uint64_t commit = m.commit < reply.index ? m.commit : reply.index;
            if (commit > r->commit) r->commit = commit;
        }
        reply.ok = 1;
    } else if (m.term == r->term && m.ok) {
        if (m.command == voted && r->role == candidate) {
            memset(r->matched, 0, sizeof r->matched);
            r->role = leader;
        } else if (m.command == appended && r->role == leader &&
                   m.index <= r->used && m.index > r->matched[m.from - 1]) {
            r->matched[m.from - 1] = m.index;
            if (m.index > r->commit && previous(r, m.index) == r->term) r->commit = m.index;
        }
    }
    return reply;
}
