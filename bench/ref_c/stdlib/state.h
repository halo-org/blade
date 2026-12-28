#ifndef STDLIB_STATE_H
#define STDLIB_STATE_H

#include "collections.h"
#include <openssl/evp.h>

int issue(EVP_PKEY *key, uint64_t audience, const uint8_t data[256], uint8_t text[484]);
int verify(EVP_PKEY *pub, uint64_t audience, uint64_t now, const uint8_t text[484],
           uint8_t out[256]);

struct trace_event {
    uint64_t sequence, time;
    uint32_t actor;
    uint16_t kind;
    uint8_t data[32];
};
int record_event(struct byte_ring *q, const struct trace_event *event);
int pop_event(struct byte_ring *q, uint64_t next, struct trace_event *event);
uint64_t trace_digest(const struct byte_ring *q);

enum role { follower, candidate, leader };
enum command { none, vote, voted, append_entry, appended };
struct log_entry { uint64_t term, value; };
struct node {
    uint64_t id, term, vote, used, commit, matched[3];
    enum role role;
    struct log_entry log[32];
};
struct message {
    enum command command;
    uint64_t from, to, term, index, prev, commit;
    struct log_entry entry;
    int ok;
};
int timeout_node(struct node *r);
int propose(struct node *r, uint64_t value);
struct message request(const struct node *r, uint64_t peer);
struct message receive(struct node *r, struct message m);

#endif
