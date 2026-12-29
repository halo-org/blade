#ifndef STDLIB_PORTS_H
#define STDLIB_PORTS_H

#include "reference.h"

/* Local sender without a receiver. There are no incoming credit updates. */
struct port { unsigned remaining; int opened, stopped; };
struct sender { struct port ports[16]; unsigned parity; };
enum send_status { sent_ok=0, short_packet=2, exhausted=3, invalid_port=4 };
enum send_status send_packet(struct sender *sender, unsigned kind, unsigned id,
                             unsigned value, const uint8_t *payload, size_t n,
                             uint8_t *out, size_t room);

#endif
