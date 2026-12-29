#ifndef BLADE_REF_SOCKETOUT_H
#define BLADE_REF_SOCKETOUT_H

#include "reference.h"

struct socket_sender {
    uint8_t frame[148];
    size_t written, pending;
    int server, closing, fragmented;
};

int queue_socket(struct socket_sender *s, unsigned op, int final,
                 const uint8_t *data, size_t n, uint32_t key);
size_t flush_socket(struct socket_sender *s, uint8_t *out, size_t room);

#endif
