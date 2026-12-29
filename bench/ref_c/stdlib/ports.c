#include "ports.h"

enum send_status send_packet(struct sender *sender, unsigned kind, unsigned id,
                             unsigned value, const uint8_t *payload, size_t n,
                             uint8_t *out, size_t room) {
    if (kind == 6 || kind == 7) {
        if (id || n || value > 255) return invalid_port;
    } else {
        if (!id || id > 16 || (kind != 2 && (n || value))) return invalid_port;
        struct port *p = &sender->ports[id-1];
        struct port next = *p;
        if (kind == 1) {
            if (id%2 != sender->parity || p->opened) return invalid_port;
            next = (struct port){64, 1, 0};
        } else {
            if (!p->opened || p->stopped) return invalid_port;
            if (kind == 2) {
                if (!value || value > 64 || n != value) return invalid_port;
                if (p->remaining < value) return exhausted;
                next.remaining -= value;
            } else if (kind == 4 || kind == 5) next.stopped = 1;
            else return invalid_port;
        }
        if (room < 3+n) return short_packet;
        *p = next;
    }
    if (room < 3+n) return short_packet;
    out[0] = kind;
    out[1] = id;
    out[2] = value;
    if (n) memcpy(out+3, payload, n);
    return sent_ok;
}
