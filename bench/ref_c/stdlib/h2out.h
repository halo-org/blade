#ifndef BLADE_REF_H2OUT_H
#define BLADE_REF_H2OUT_H

#include "reference.h"

struct h2_sender {
    unsigned client, started;
    uint32_t last, pending;
};

struct sent_frame {
    size_t bytes;
    unsigned status;
};

struct sent_frame send_frame(struct h2_sender *s, uint8_t *out, size_t room,
                             uint8_t type, uint8_t flags, uint32_t stream,
                             const uint8_t *p, size_t n, int connection, int credit);
#endif
