#ifndef BLADE_REF_DISPATCH_H
#define BLADE_REF_DISPATCH_H

#include "reference.h"

enum signal_kind { input_bytes, sent_bytes, would_block, end_input, reset_peer, idle_timeout };
enum interest { reading, writing, finished, malformed, reset, expired };
struct echo_session {
    uint8_t bytes[64];
    size_t size, remaining;
    enum interest mode;
    int draining;
};
struct plan { enum interest action; size_t used, from, to; };
struct plan dispatch(struct echo_session *c, enum signal_kind event, const uint8_t *data, size_t n);

#endif
